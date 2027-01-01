// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/aboutwindow.h"
#include "ui/graphhover_p.h"
#include "ui/labeltips_p.h"
#include "preferences/preferences.h"
#include "preferences/clocksettings.h"
#include "preferences/privaction.h"
#include "helper/privhelper.h"
#include "preferences/privlauncher.h"
#include "helper/privprotocol.h"
#include "privlauncher_test.h"
#include "processes/appcontrol.h"
#include "disk/diskpage.h"
#include "network/netpage.h"
#include "gpu/gpupage.h"
#include "gpu/gpuhelper.h"
#include <QComboBox>
#include <QTabBar>
#include <QAbstractItemView>
#include "processes/procpage.h"
#include "network-fixture.h"
#include "data/detached_p.h"
#include "barrier.h"
#include "hang.h"
#include "screenshot-fixture.h"
#include "processes/windowtasks.h"
#include "app/foreignclose_p.h"
#include <QDialogButtonBox>

#include <KIconLoader>

#include <QAbstractScrollArea>
#include <QAccessible>
#include <QActionGroup>
#include <QAbstractButton>
#include <QContextMenuEvent>
#include <QDBusMessage>
#include <QDir>
#include <QEnterEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGroupBox>
#include <QHeaderView>
#include <QHelpEvent>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QTableView>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QListWidget>
#include <QStackedWidget>
#include <QToolButton>
#include <QToolTip>
#include <QSizeGrip>
#include <QLayout>
#include <QMessageBox>
#include <QPainter>
#include <QProcess>
#include <QProxyStyle>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStandardItemModel>
#include <QScopeGuard>
#include <QSemaphore>
#include <QShowEvent>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QThreadPool>
#include <QTimer>
#include <QTranslator>
#include <QTreeView>
#include <QWindow>
#include <QtTest>
#include <QtTest/qtestspontaneevent.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <atomic>
#include <limits>
#include <memory>
#include <unistd.h>
#include <csignal>
#include <fcntl.h>
#include <dirent.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fstream>

using namespace Qt::StringLiterals;

namespace
{
struct PowercapTrace {
    QByteArray path;
    std::atomic<int> opens{};
    std::atomic<bool> onGui{}, pause{};
    QSemaphore resume;
};
std::atomic<PowercapTrace *> powercapTrace{};

struct PauseTrace {
    QString root;
    QStringList files;
};
std::atomic<PauseTrace *> pauseTrace{};

void tracePauseRead(int fd)
{
    if (auto *trace = pauseTrace.load()) {
        const auto file = QFile::symLinkTarget(u"/proc/self/fd/%1"_s.arg(fd));
        if (file.startsWith(trace->root))
            trace->files << file.sliced(trace->root.size());
    }
}

struct NetworkReadTrace {
    ino_t stat = 0, meminfo = 0;
    QStringList calls;
};

std::atomic<NetworkReadTrace *> networkReadTrace{};

struct ProcessReadTrace {
    ino_t stat = 0, meminfo = 0;
    QList<ino_t> rollups;
    QStringList calls;
    int walks = 0, freshRollups = 0;
};

std::atomic<ProcessReadTrace *> processReadTrace{};
std::atomic<ScreenshotFixture::ReadTrace *> screenshotReadTrace{};

class NetworkEventTransport final : public NetworkTestFixture::FakeTransport
{
public:
    NetworkEventTransport(int &opened, int &closed, int &drains)
        : m_opened(opened), m_closed(closed), m_drains(drains) {}
    NetworkEventTransport(const NetworkEventTransport &) = delete;
    NetworkEventTransport &operator=(const NetworkEventTransport &) = delete;
    ~NetworkEventTransport() override { close(); }

    bool open(quint32) override
    {
        m_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (m_fd < 0)
            return false;
        ++m_opened;
        return true;
    }

    void close() override
    {
        if (m_fd < 0)
            return;
        ::close(std::exchange(m_fd, -1));
        ++m_closed;
    }

    int descriptor() const override { return m_fd; }
    int receive(std::vector<std::byte> &buffer, quint32 &sender, std::chrono::milliseconds wait) override
    {
        if (!frames.empty())
            ++m_drains;
        else {
            eventfd_t value;
            eventfd_read(m_fd, &value);
        }
        return FakeTransport::receive(buffer, sender, wait);
    }

    void post(const NetworkTestFixture::Reply &reply)
    {
        event(reply);
        QCOMPARE(eventfd_write(m_fd, 1), 0);
    }

private:
    int &m_opened, &m_closed, &m_drains;
    int m_fd = -1;
};
}

extern "C" DIR *__real_opendir(const char *path);
extern "C" DIR *__wrap_opendir(const char *path)
{
    if (auto *trace = powercapTrace.load(); trace && trace->path == path) {
        const bool gui = QThread::currentThread() == qApp->thread();
        if (gui)
            trace->onGui = true;
        ++trace->opens;
        if (!gui && trace->pause.exchange(false))
            trace->resume.tryAcquire(1, 5000);
    }
    return __real_opendir(path);
}

static std::atomic<ino_t> failedPmuRead{0};
extern "C" ssize_t __real_pread(int fd, void *buffer, size_t count, off_t offset);
extern "C" ssize_t __wrap_pread(int fd, void *buffer, size_t count, off_t offset)
{
    if (const auto inode = failedPmuRead.load()) {
        struct stat st{};
        if (!fstat(fd, &st) && st.st_ino == inode) {
            errno = EIO;
            return -1;
        }
    }
    tracePauseRead(fd);
    if (auto *trace = networkReadTrace.load()) {
        struct stat info{};
        if (::fstat(fd, &info) == 0) {
            if (info.st_ino == trace->stat)
                trace->calls << u"stat"_s;
            if (info.st_ino == trace->meminfo)
                trace->calls << u"meminfo"_s;
        }
    }
    if (auto *trace = processReadTrace.load()) {
        struct stat info{};
        if (::fstat(fd, &info) == 0) {
            if (info.st_ino == trace->stat)
                trace->calls << u"stat"_s;
            if (info.st_ino == trace->meminfo)
                trace->calls << u"meminfo"_s;
        }
    }
    return __real_pread(fd, buffer, count, offset);
}

extern "C" int __real_openat(int directory, const char *name, int flags, ...);
extern "C" int __wrap_openat(int directory, const char *name, int flags, ...)
{
    if (auto *trace = processReadTrace.load(); trace && directory >= 0 && QByteArrayView(name) == "stat") {
        trace->calls << u"process"_s;
        ++trace->walks;
    }
    return __real_openat(directory, name, flags);
}

// Simulate another owner's proc directory without changing any real UID.
static thread_local QByteArray otherOwner;
extern "C" int __real_stat(const char *, struct stat *);
extern "C" int __wrap_stat(const char *path, struct stat *info)
{
    const int result = __real_stat(path, info);
    if (!result && !otherOwner.isEmpty() && otherOwner == path)
        ++info->st_uid;
    return result;
}

// A fixture process with a "locked" file refuses to show its executable and
// its mount namespace.
extern "C" ssize_t __real_readlink(const char *path, char *target, size_t size);
extern "C" ssize_t __wrap_readlink(const char *path, char *target, size_t size)
{
    const std::string_view file(path);
    for (const auto link : {std::string_view("exe"), std::string_view("ns/mnt")}) {
        if (file.ends_with(link) && file.substr(0, file.size() - link.size()).ends_with('/')
            && ::access((std::string(file.substr(0, file.size() - link.size())) + "locked").c_str(), F_OK) == 0) {
            errno = EACCES;
            return -1;
        }
    }
    return __real_readlink(path, target, size);
}

static std::function<void()> onNamespace; // Before the mount namespace of a process is read.
extern "C" ssize_t __real_readlinkat(int directory, const char *name, char *target, size_t size);
extern "C" ssize_t __wrap_readlinkat(int directory, const char *name, char *target, size_t size)
{
    if (std::strcmp(name, "exe") == 0 && ::faccessat(directory, "locked", F_OK, 0) == 0) {
        errno = EACCES;
        return -1;
    }
    if (onNamespace && QByteArrayView(name).endsWith("/ns/mnt"))
        onNamespace();
    return __real_readlinkat(directory, name, target, size);
}

extern "C" ssize_t __real_read(int fd, void *buffer, size_t count);
extern "C" ssize_t __wrap_read(int fd, void *buffer, size_t count)
{
    tracePauseRead(fd);
    if (auto *trace = processReadTrace.load()) {
        struct stat info{};
        if (::fstat(fd, &info) == 0 && trace->rollups.contains(info.st_ino)) {
            trace->calls << u"rollup"_s;
            ++trace->freshRollups;
        }
    }
    auto *screenshot = screenshotReadTrace.load();
    bool screenshotPipe = false;
    if (screenshot && screenshot->pipe.load()) {
        struct stat info{};
        screenshotPipe = ::fstat(fd, &info) == 0 && info.st_ino == screenshot->pipe.load();
    }
    const auto bytes = __real_read(fd, buffer, count);
    if (screenshotPipe && bytes > 0)
        screenshot->bytes += bytes;
    return bytes;
}

namespace
{
struct Fixture {
    QTemporaryDir dir;
    About::SystemPaths paths{dir.path(), {dir.filePath(u"usr/share"_s)}, {u"KDE"_s}, getuid(), {}};

    void write(const QString &relative, const QByteArray &bytes)
    {
        QFile file(dir.filePath(relative));
        QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    void clockFiles()
    {
        write(u"sys/bus/event_source/devices/msr/type"_s, "12\n");
        write(u"sys/bus/event_source/devices/msr/events/aperf"_s, "event=0x01\n");
        write(u"sys/bus/event_source/devices/msr/events/mperf"_s, "event=0x02\n");
        write(u"proc/sys/kernel/perf_event_paranoid"_s, "0\n");
    }

    void hybridCpu()
    {
        write(u"sys/devices/system/cpu/online"_s, "0-1\n");
        write(u"sys/devices/system/cpu/present"_s, "0-1\n");
        write(u"sys/devices/cpu_core/cpus"_s, "0\n");
        write(u"sys/devices/cpu_atom/cpus"_s, "1\n");
        write(u"sys/devices/system/cpu/cpu0/topology/core_cpus_list"_s, "0\n");
        write(u"sys/devices/system/cpu/cpu1/topology/core_cpus_list"_s, "1\n");
        write(u"sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"_s, "5000000\n");
        write(u"sys/devices/system/cpu/cpu1/cpufreq/scaling_cur_freq"_s, "4000000\n");
        write(u"proc/stat"_s, "cpu 2 0 0 20\ncpu0 1 0 0 10\ncpu1 1 0 0 10\nintr 0\n");
    }

    void app(const QString &id, int pid, const QByteArray &name, const QByteArray &extra = {})
    {
        const auto slice = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(paths.uid);
        write(slice + u"app-%1-123.scope/cgroup.procs"_s.arg(id), QByteArray::number(pid) + '\n');
        write(u"usr/share/applications/%1.desktop"_s.arg(id), "[Desktop Entry]\nType=Application\nName=" + name + '\n' + extra);
    }

    void pss(int pid, int kib)
    {
        write(u"proc/%1/smaps_rollup"_s.arg(pid), "Pss: " + QByteArray::number(kib) + " kB\n");
    }
};

// Local disks for the real scanner and collector.
struct DiskFixture : Fixture {
    int next = 1;

    void disk(const QString &name)
    {
        const auto pci = u"sys/devices/pci0000:00/0000:%1:00.0"_s.arg(next, 2, 10, u'0');
        const auto folder = pci + u"/block/"_s + name;
        write(folder + u"/size"_s, "2000\n");
        write(folder + u"/hidden"_s, "0\n");
        write(folder + u"/removable"_s, "0\n");
        write(folder + u"/events"_s, "\n");
        write(folder + u"/diskseq"_s, QByteArray::number(next++) + '\n');
        write(folder + u"/queue/iostats"_s, "1\n");
        write(folder + u"/queue/rotational"_s, "0\n");
        write(pci + u"/model"_s, "Disk " + name.toLatin1() + '\n');
        counters(folder, 0);
        QVERIFY(QDir().mkpath(paths.path(u"sys/bus/pci"_s)) && QDir().mkpath(paths.path(u"sys/block"_s)));
        QVERIFY(QFile::link(paths.path(u"sys/bus/pci"_s), paths.path(pci + u"/subsystem"_s)));
        QVERIFY(QFile::link(paths.path(pci), paths.path(folder + u"/device"_s)));
        QVERIFY(QFile::link(paths.path(folder), paths.path(u"sys/block/"_s + name)));
    }

    void counters(const QString &folder, int n)
    {
        const auto value = QByteArray::number(n);
        write(folder + u"/stat"_s, value + " 0 " + value + " 0 " + value + " 0 " + value + " 0 0 " + value + " 0\n");
    }

    void work(const QString &name, int n) { counters(u"sys/block/"_s + name, n); }

    void remove(const QString &name)
    {
        const auto folder = QFileInfo(paths.path(u"sys/block/"_s + name)).canonicalFilePath();
        QVERIFY(QFile::remove(paths.path(u"sys/block/"_s + name)) && QDir(folder).removeRecursively());
    }
};

struct CpuClockTrace {
    QList<std::chrono::nanoseconds> reads;

    About::CpuSampleTime read()
    {
        const auto clock = [](clockid_t id) {
            timespec ts{};
            clock_gettime(id, &ts);
            return std::chrono::seconds(ts.tv_sec) + std::chrono::nanoseconds(ts.tv_nsec);
        };
        const auto before = clock(CLOCK_MONOTONIC);
        const auto boot = clock(CLOCK_BOOTTIME);
        const auto after = clock(CLOCK_MONOTONIC);
        reads.append(after);
        return {after, boot, after - before};
    }
};

struct EndTaskFixture : Fixture {
    About::EndTaskSource source{
        paths.path(u"proc"_s), paths.uid,
        [this] { ++sessionReads; return sessions; },
        [this](int pid) {
            const int fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
            const std::scoped_lock lock(mutex); // Two actions can be here at once.
            if (fd >= 0)
                handles.insert(fd, pid);
            return fd;
        },
        [this](int fd, int signal) {
            const std::scoped_lock lock(mutex);
            sent.append({handles.value(fd), signal});
            return 0;
        },
        {}
    };
    std::mutex mutex;
    QHash<int, int> handles;
    QList<std::pair<int, int>> sent;
    int sessions = 1;
    std::atomic_int sessionReads = 0;

    void process(int pid, const QByteArray &scope = {}, const QByteArray &environment = {},
                 const QString &executable = u"/usr/bin/sleep"_s)
    {
        const auto directory = u"proc/%1/"_s.arg(pid);
        write(directory + u"environ"_s, environment);
        write(directory + u"cgroup"_s, "0::" + scope + '\n');
        const auto link = dir.filePath(directory + u"exe"_s);
        QFile::remove(link);
        QVERIFY(QFile::link(executable, link));
    }

    void command(int pid, const QByteArray &comm, const QByteArray &cmdline, uint savedUid, int parent = 1)
    {
        const auto directory = u"proc/%1/"_s.arg(pid);
        const auto id = QByteArray::number(pid);
        const auto uid = QByteArray::number(paths.uid);
        write(directory + u"stat"_s, id + " (" + comm + ") S " + QByteArray::number(parent) + " 1 1" + QByteArray(" 0").repeated(15) + " 77 0 0\n");
        write(directory + u"status"_s, "Name:\t" + comm + "\nTgid:\t" + id + "\nPid:\t" + id + "\nUid:\t" + uid + '\t' + uid
              + '\t' + QByteArray::number(savedUid) + '\t' + uid + '\n');
        write(directory + u"cmdline"_s, cmdline);
    }

    // Like PR_SET_DUMPABLE 0: the command can be read, exe and environ can't.
    void lock(int pid)
    {
        const auto directory = u"proc/%1/"_s.arg(pid);
        command(pid, "vault", "vault", paths.uid);
        write(directory + u"locked"_s, {});
        QCOMPARE(::chmod(QFile::encodeName(dir.filePath(directory + u"environ"_s)).constData(), 0), 0);
    }

    void unlock(int pid)
    {
        const auto directory = u"proc/%1/"_s.arg(pid);
        QVERIFY(QFile::remove(dir.filePath(directory + u"locked"_s)));
        QCOMPARE(::chmod(QFile::encodeName(dir.filePath(directory + u"environ"_s)).constData(), 0600), 0);
    }
};

bool hasDisplayFile(QProcess &process, const QByteArray &display)
{
    QFile environment(u"/proc/%1/environ"_s.arg(process.processId()));
    return environment.open(QIODevice::ReadOnly)
        && About::graphicalDisplays(environment.readAll()).x11 == display;
}

bool startEndTaskChild(QProcess &process, const QString &executable, const QByteArray &display)
{
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove(u"WAYLAND_DISPLAY"_s);
    env.insert(u"DISPLAY"_s, QString::fromLatin1(display));
    process.setProcessEnvironment(env);
    process.start(executable, {u"30"_s});
    return process.waitForStarted() && QTest::qWaitFor([&] { return hasDisplayFile(process, display); });
}

QString plainTooltip(const QString &html)
{
    QTextDocument document;
    document.setHtml(html);
    return document.toPlainText();
}

#ifdef __SANITIZE_THREAD__
constexpr bool ThreadSanitizer = true; // It has a thread of its own with the name of the program.
#else
constexpr bool ThreadSanitizer = false;
#endif

// Whether no step of an action is running any more, without delivering a result.
bool stepsDone()
{
    for (int i = 0; i < 1000; ++i) {
        bool running = false;
        for (const auto &task : QDir(u"/proc/self/task"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile comm(u"/proc/self/task/"_s + task + u"/comm"_s);
            if (!comm.open(QIODevice::ReadOnly))
                continue;
            // One that has just begun still has the name of the program.
            const auto name = comm.readAll();
            running |= name == "ptm-action\n" || (name == "about-window-te\n" && task != QString::number(getpid()) && !ThreadSanitizer);
        }
        if (!running)
            return true;
        QTest::qSleep(5);
    }
    return false;
}

void requestContextMenu(QTreeView *tree, const QPoint &pos,
                        QContextMenuEvent::Reason reason = QContextMenuEvent::Mouse)
{
    QContextMenuEvent event(reason, pos, tree->viewport()->mapToGlobal(pos));
    QApplication::sendEvent(tree->viewport(), &event);
}

struct TestWindowTasks final : About::WindowTasks {
    TestWindowTasks()
    {
        appId = Qt::UserRole + 1;
        pid = Qt::UserRole + 2;
        closable = Qt::UserRole + 3;
    }

    QAbstractItemModel *create(QObject *parent) override
    {
        ++creations;
        model = new QStandardItemModel(parent);
        if (includeOwnWindow)
            add(getpid(), QString(About::TaskManagerId));
        if (onCreate)
            onCreate();
        return model;
    }

    void add(int windowPid, const QString &windowAppId, bool canClose = true)
    {
        auto *item = new QStandardItem;
        item->setData(windowAppId, appId);
        item->setData(windowPid, pid);
        item->setData(canClose, closable);
        model->appendRow(item);
    }

    QStandardItem *find(int windowPid) const
    {
        for (int i = 0; i < model->rowCount(); ++i) {
            if (model->item(i)->data(pid).toInt() == windowPid)
                return model->item(i);
        }
        return nullptr;
    }

    void remove(int windowPid)
    {
        auto *item = find(windowPid);
        QVERIFY(item);
        QVERIFY(model->removeRow(item->row()));
    }

    void add(const About::AppMemory &app)
    {
        add(app.pids.values().front().toInt(), app.id);
    }

    void closeWindow(QAbstractItemModel *, const QModelIndex &index) override
    {
        closed.append(index.data(pid).toString());
        if (onClose)
            onClose();
    }

    Kind list = KWin;
    Kind kind(QAbstractItemModel *) const override { return list; }

    void foreign(int handle, const QString &name, int parent = 0, const QString &title = {})
    {
        auto *item = new QStandardItem(title);
        item->setData(name, appId);
        item->setData(handle, Handle);
        item->setData(parent, ParentHandle);
        item->setData(handle, pid); // For the recording sender only.
        item->setData(true, closable);
        model->appendRow(item);
    }

    bool includeOwnWindow = true;
    QPointer<QStandardItemModel> model;
    QStringList closed;
    std::function<void()> onCreate, onClose;
    int creations = 0;
};
}

class MockNotifications : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")

public:
    QStringList bodies;
    QList<qint32> timeouts;
    QList<quint32> replacements;
    QList<quint32> closedIds;
    quint32 nextId = 41;
    bool holdNext = true;
    QDBusMessage heldReply;

public Q_SLOTS:
    quint32 Notify(const QString &, quint32 replacesId, const QString &, const QString &,
                   const QString &body, const QStringList &, const QVariantMap &, qint32 timeout,
                   const QDBusMessage &request)
    {
        bodies.append(body);
        timeouts.append(timeout);
        replacements.append(replacesId);
        const auto id = replacesId ? replacesId : nextId++;
        if (holdNext) {
            holdNext = false;
            request.setDelayedReply(true);
            heldReply = request.createReply(QVariant::fromValue(id));
        }
        return id;
    }

    void CloseNotification(quint32 id)
    {
        closedIds.append(id);
    }
};

namespace
{
// Over a label's text, where its tooltip shows (labeltips_p.h); the
// centre of anything else.
QPoint textCenter(QWidget *widget)
{
    const auto *label = qobject_cast<QLabel *>(widget);
    return label ? About::labelTextArea(label).center() : widget->rect().center();
}
}

class AboutWindowTest : public QObject
{
    Q_OBJECT

    using Window = About::AboutWindow;
    std::unique_ptr<ScreenshotFixture::FakeKWin> m_fakeScreenshot;
    std::optional<About::Screenshot::Source> m_screenshotSource;

    struct TestClockEvents final : About::ClockCounters {
        std::atomic_bool gate = false;
        QSemaphore entered, resume;
        int opens = 0, reads = 0;
        int leader = -1;
        int live = 0, memberError = 0;
        int discover() override { return 0; }
        std::optional<int> liveValue() override { return live; }
        unsigned localBaseMHz() override { return 3700; }
        std::optional<unsigned> baseMHz(int) override { return 3700; }
        int openEvent(int, int group) override
        {
            ++opens;
            if (group >= 0 && memberError)
                return -memberError;
            int fd = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
            if (group < 0)
                leader = fd;
            return fd;
        }
        ssize_t readGroup(int, int, Endpoint &out) override
        {
            if (gate.exchange(false)) {
                entered.release();
                resume.acquire();
            }
            const auto n = quint64(++reads);
            out = {2, n * 500000000, n * 500000000, n * 4000000, n * 3700000};
            return sizeof(out);
        }
    };

    // Keep the "When minimized or hidden" switch off, also if the settings
    // of this window finish loading later.
    static void stopWhenHidden(Window &w)
    {
        w.m_record.hidden = false;
        w.m_clockSettings->loaded = [&w](About::UserSettings settings) {
            settings.record.hidden = false;
            w.applySettings(settings);
        };
    }

    static void useNetworkFixture(Window &w, NetworkTestFixture::Fixture &f)
    {
        namespace N = NetworkTestFixture;
        w.m_makeNetworkCollector = [&f] {
            // Reuse the fixture's scripted replies on the window's transports.
            const auto socket = [](N::FakeTransport *&transport) {
                auto next = std::make_unique<N::FakeTransport>();
                next->respond = transport->respond;
                transport = next.get();
                return next;
            };
            return std::make_unique<About::NetworkCollector>(f.paths, socket(f.routeSocket),
                socket(f.wifiSocket), [&] { return f.now; });
        };
    }

    // Deliver watcher signals for fake ticks without a wall-clock timer.
    static void settleSamples(Window &w)
    {
        for (int i = 0; i < 8 && w.m_refreshActive; ++i) {
            w.m_watcher.waitForFinished();
            QCoreApplication::sendPostedEvents(&w.m_watcher);
        }
        QVERIFY(!w.m_refreshActive);
    }

    static About::AppMemory closeRow(const QString &id, std::initializer_list<int> pids)
    {
        About::AppMemory app;
        app.id = id;
        app.name = id;
        for (int pid : pids) {
            const auto key = QString::number(pid);
            app.pids.insert(key);
            app.controlExecutables.insert(key, u"/usr/bin/sleep"_s);
        }
        return app;
    }

    static void publishCloseRows(Window &window, QList<About::AppMemory> apps, std::optional<quint64> total = {})
    {
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive && !window.m_immediateSamplePending);
        Window::Refresh refresh{};
        refresh.task.page = Window::Page::Applications;
        refresh.memory.emplace().apps = std::move(apps);
        refresh.memory->total = total;
        QSignalSpy applied(&window.m_watcher, &QFutureWatcherBase::finished);
        window.m_watcher.setFuture(QtFuture::makeReadyValueFuture(std::move(refresh)));
        QTRY_COMPARE(applied.size(), 1);
    }

    static void selectCloseRow(Window &window, const QString &name)
    {
        auto *tree = window.m_apps;
        const auto rows = tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, name, 1, Qt::MatchExactly);
        QVERIFY(!rows.isEmpty());
        tree->setCurrentIndex(rows.front());
        QVERIFY(window.m_closeApplication->isEnabled());
    }

    static void checkCloseReleased(Window &window, const TestWindowTasks &tasks, const EndTaskFixture &fixture)
    {
        QTRY_VERIFY_WITH_TIMEOUT(window.m_closes.isEmpty() && !tasks.model, 6000);
        QVERIFY(!window.m_tasks && !window.m_closeSettleTimer && !window.m_closeSignals);
        for (int fd : fixture.handles.keys()) {
            errno = 0;
            QCOMPARE(fcntl(fd, F_GETFD), -1);
            QCOMPARE(errno, EBADF);
        }
    }

    // One AMD card, one adapter, a clock the test moves, and every switch.
    struct RecordFixture {
        using Page = Window::Page;
        using Kind = Window::SampleKind;
        using Counts = QList<int>; // CPU, Memory, Network, GPU, Disk
        static constexpr std::array Pages{Page::Cpu, Page::Memory, Page::Network, Page::Gpu, Page::Disk};
        static constexpr std::array Switches{&About::RecordGraphs::cpu, &About::RecordGraphs::memory,
                                             &About::RecordGraphs::network, &About::RecordGraphs::gpu,
                                             &About::RecordGraphs::disk};
        NetworkTestFixture::Fixture f;
        Window w;
        int opens = 0, closes = 0, drains = 0, scans = 0, diskWatches = 0;
        QString gpu = u"sys/bus/pci/devices/0000:01:00.0/"_s;
        PauseTrace trace;
        QList<Kind> tasks;

        explicit RecordFixture(qint64 behindMs = 0) : w(prepare(f, behindMs)), trace{f.dir.path() + u'/', {}}
        {
            w.m_timer->disconnect(&w);
            w.m_clockSettings->loaded = {};
            w.m_machine = About::readMachineInfo(f.paths);
            About::GpuInfo card;
            card.driver = u"amdgpu"_s;
            card.pciAddress = u"0000:01:00.0"_s;
            w.m_machine->gpus = {card};
            f.file(gpu + u"drm/card0/dev"_s, "1:3");
            f.file(gpu + u"power/runtime_status"_s, "active");
            f.file(gpu + u"power/control"_s, "on");
            f.file(gpu + u"gpu_busy_percent"_s, "32");
            f.file(gpu + u"mem_info_vram_used"_s, "512");
            f.file(gpu + u"mem_info_vram_total"_s, "1024");
            QVERIFY(QFile::link(card.driver, f.paths.path(gpu + u"driver"_s)));
            const auto clock = [this] { return About::CpuSampleTime{f.now, f.now}; };
            w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
            w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
            useNetworkFixture(w, f);
            w.m_makeDiskWatcher = [this] {
                ++diskWatches;
                return std::unique_ptr<About::DiskWatcher>{};
            };
            // Lists the disks at once, without the thread.
            w.m_makeDiskScanner = [this](About::DiskScanner::Publish publish) {
                ++scans;
                auto disks = *About::listDisks(f.paths);
                for (auto &disk : disks.disks)
                    About::readDiskCounting(disk, f.paths);
                publish(disks);
                return std::unique_ptr<About::DiskScanner>{};
            };
            w.m_makeNetworkWatcher = [this] {
                return std::make_unique<About::NetworkWatcher>(
                    std::make_unique<NetworkEventTransport>(opens, closes, drains));
            };
            connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [this] {
                tasks << w.m_watcher.future().result().task.kind;
            });
            pauseTrace = &trace;
        }
        ~RecordFixture() { pauseTrace = nullptr; }

        static About::SystemPaths prepare(NetworkTestFixture::Fixture &f, qint64 behindMs)
        {
            f.device(u"eth2"_s, 2);
            f.now = std::chrono::milliseconds(About::cpuHistoryTimeMs() - behindMs);
            f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
            const auto pci = u"sys/devices/pci0000:00/0000:09:00.0"_s;
            const auto disk = pci + u"/block/sda"_s;
            for (const auto &[file, value] : {std::pair(u"/size"_s, "2000\n"), std::pair(u"/hidden"_s, "0\n"),
                                              std::pair(u"/removable"_s, "0\n"), std::pair(u"/diskseq"_s, "1\n"),
                                              std::pair(u"/queue/iostats"_s, "1\n"), std::pair(u"/queue/rotational"_s, "0\n")})
                f.file(disk + file, value);
            for (const auto &[target, link] : {std::pair(u"sys/bus/pci"_s, pci + u"/subsystem"_s), std::pair(pci, disk + u"/device"_s),
                                               std::pair(disk, u"sys/block/sda"_s)}) {
                const auto place = f.paths.path(link);
                if (!QDir().mkpath(f.paths.path(target)) || !QDir().mkpath(QFileInfo(place).path())
                    || !QFile::link(f.paths.path(target), place))
                    qFatal("No fixture disk");
            }
            stat(f);
            return f.paths;
        }
        static void stat(NetworkTestFixture::Fixture &f)
        {
            const auto n = QByteArray::number(f.now.count() / 1000000);
            const auto fields = n + " 0 0 " + n + "\n";
            f.file(u"proc/stat"_s, "cpu " + fields + "cpu0 " + fields);
            f.file(u"sys/devices/pci0000:00/0000:09:00.0/block/sda/stat"_s, n + " 0 " + n + " 0 " + n + " 0 " + n + " 0 0 " + n + " 0\n");
        }
        void advance(int ms = 2000)
        {
            f.now += std::chrono::milliseconds(ms);
            f.rx += ms;
            stat(f);
        }
        void tick(int times = 1, int ms = 2000)
        {
            for (int i = 0; i < times; ++i) {
                QCoreApplication::sendPostedEvents(&w, QEvent::MetaCall); // A new list of disks.
                advance(ms);
                w.refresh();
                settleSamples(w);
            }
        }
        void open(Page page)
        {
            w.selectPage(page);
            w.show();
            QTRY_VERIFY(w.m_visibleSampling && !w.m_refreshActive);
        }
        void select(Page page)
        {
            w.selectPage(page);
            settleSamples(w);
        }
        // The event that ends the exposure can come late. After show() it
        // would hide the window a second time.
        void showAgain()
        {
            QTRY_VERIFY(!w.windowHandle()->isExposed());
            w.show();
            QTRY_VERIFY(w.m_visibleSampling && !w.m_refreshActive);
        }
        void set(About::RecordGraphs record)
        {
            auto next = w.settings();
            next.record = record;
            w.applySettings(next);
        }
        void flip(bool About::RecordGraphs::*graph, bool on)
        {
            auto record = w.m_record;
            record.*graph = on;
            set(record);
        }
        // Points with a value, and gaps between two of them.
        template <class Ring, class Valid>
        static std::pair<int, int> count(const Ring &ring, Valid valid)
        {
            int points = 0, gaps = 0;
            for (int i = 0; i < ring.size(); ++i) {
                if (!valid(ring[i]))
                    continue;
                gaps += points && ring[i].breakBefore;
                ++points;
            }
            return {points, gaps};
        }
        const About::DiskSeries *disk() const
        {
            const auto &disks = w.m_diskStore.inventory().disks;
            return disks.isEmpty() ? nullptr : w.m_diskStore.series(disks.front().id);
        }
        QList<std::pair<int, int>> rings() const
        {
            const auto any = [](const auto &) { return true; };
            const auto *net = w.m_networkStore.series(2);
            return {count(w.m_cpuHistory, [](const auto &p) { return p.p.has_value(); }),
                    count(w.m_memoryHistory, [](const auto &p) { return p.inUseKib.has_value(); }),
                    net ? count(net->history, any) : std::pair{0, 0},
                    w.m_gpuStore.count() ? count(w.m_gpuStore.history(0), any) : std::pair{0, 0},
                    disk() ? count(disk()->history, any) : std::pair{0, 0}};
        }
        Counts points() const
        {
            Counts out;
            for (const auto &[points, gaps] : rings())
                out << points;
            return out;
        }
        Counts gaps() const
        {
            Counts out;
            for (const auto &[points, gaps] : rings())
                out << gaps;
            return out;
        }
        static Counts plus(Counts counts, const Counts &more)
        {
            for (int i = 0; i < counts.size(); ++i)
                counts[i] += more[i];
            return counts;
        }
        bool read(const QString &file) const { return trace.files.contains(file); }
    };
    static constexpr About::RecordGraphs NothingRecords{false, false, false, false, false, true};

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY2(ScreenshotFixture::privateBus(), "Run via tests/private-gui-session.sh or CTest.");
        // The nested PID namespace runs only the process-action case.
        const auto args = QCoreApplication::arguments();
        if (args.size() == 2 && args.at(1) == u"endTaskPidReuse"
            && qEnvironmentVariableIsSet("PTM_TEST_OUTER_PID_NAMESPACE"))
            return;
        m_screenshotSource.emplace(About::Screenshot::Source{
            .bus = QDBusConnection::sessionBus(), .pid = int(getpid()),
            .captureTimeoutMs = 250, .identityTimeoutMs = 200, .readTimeoutMs = 225});
        m_fakeScreenshot = std::make_unique<ScreenshotFixture::FakeKWin>();
        QVERIFY(m_fakeScreenshot->bind(*m_screenshotSource));
    }

    void cleanupTestCase()
    {
        m_fakeScreenshot.reset();
        m_screenshotSource.reset();
    }

    void processShortcutsAndFocus()
    {
        using Page = Window::Page;
        Fixture fixture;
        Window window(fixture.paths);
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        QVERIFY(!window.m_processPage && !window.m_processReader);
        const int floor = window.minimumWidth();
        auto *rail = window.findChild<QListWidget *>();
        const QStringList names{u"Applications"_s, u"Processes"_s, u"CPU"_s, u"Memory"_s, u"Disk"_s, u"Network"_s, u"GPU"_s};
        QCOMPARE(rail->count(), names.size());
        for (int i = 0; i < names.size(); ++i) {
            QCOMPARE(rail->item(i)->data(Qt::AccessibleTextRole).toString(), names[i]);
            const auto actions = window.actions();
            const auto action = std::ranges::find(actions, QKeySequence(Qt::CTRL | (Qt::Key_1 + i)), &QAction::shortcut);
            QVERIFY(action != actions.end());
        }
        QVERIFY(!rail->item(1)->icon().isNull());
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        for (int target = 0; target < names.size(); ++target) {
            const auto targetPage = Page(target);
            const auto other = target == 0 ? Page::Processes : Page::Applications;
            const auto key = Qt::Key(Qt::Key_1 + target);
            window.selectPage(other);
            rail->setFocus();
            QTest::keyClick(rail, key, Qt::ControlModifier);
            QCOMPARE(window.m_page, targetPage);
            window.openSettingsMenu();
            QVERIFY(window.m_settingsMenu->isVisible());
            QCOMPARE(window.m_settingsMenu->actions().first()->isVisible(), target >= 2 && target <= 6);
            QCOMPARE(window.m_toggleShareMetric->isVisible(), target == 0);
            QVERIFY(window.m_screenshotAction->isVisible());
            QTest::keyClick(window.m_settingsMenu, Qt::Key(Qt::Key_1 + int(other)), Qt::ControlModifier);
            QCOMPARE(window.m_page, other);
            QTest::keyClick(&window, key, Qt::ControlModifier);
            QCOMPARE(window.m_page, targetPage);
        }
        QVERIFY(window.m_processPage);
        QCOMPARE(window.minimumWidth(), floor);
        auto *filter = window.m_processPage->findChild<QLineEdit *>();
        auto *table = window.m_processPage->findChild<QTableView *>();
        window.selectPage(Page::Processes);
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        QTest::keyClick(&window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(filter->hasFocus());
        filter->setText(u"abcd"_s);
        filter->setCursorPosition(2);
        QTest::keyClick(filter, Qt::Key_Delete);
        QCOMPARE(filter->text(), u"abd"_s);
        window.resize(floor, window.height());
        toggle->click();
        QVERIFY(window.m_overlay->isVisible());
        QTest::keyClick(rail, Qt::Key_Escape);
        QVERIFY(!window.m_overlay->isVisible());
        QCOMPARE(filter->text(), u"abd"_s);
        window.openSettingsMenu();
        QVERIFY(window.m_settingsMenu->isVisible());
        QTest::keyClick(window.m_settingsMenu, Qt::Key_Escape);
        QVERIFY(!window.m_settingsMenu->isVisible());
        QCOMPARE(filter->text(), u"abd"_s);
        filter->setFocus();
        QTest::keyClick(filter, Qt::Key_Escape);
        QVERIFY(filter->text().isEmpty());
        QTRY_VERIFY(!window.m_refreshActive);
        About::ProcessRow sample;
        sample.identity = {45, 22};
        sample.name = u"fixture"_s;
        window.m_processPage->applySample({sample});
        table->selectRow(0);
        table->setFocus();
        QTest::keyClick(table, Qt::Key_Delete);
        QCOMPARE(table->model()->rowCount(), 1);
        QVERIFY(!QApplication::activePopupWidget() && !QApplication::activeModalWidget());
        window.selectPage(Page::Applications);
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        window.m_apps->setFocus();
        QTRY_VERIFY(window.m_apps->hasFocus());
        QTest::keyClick(window.m_apps, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(window.m_apps->hasFocus() && !filter->hasFocus());
    }

    void processSampling()
    {
        using Page = Window::Page;
        EndTaskFixture fixture;
        const auto system = [&](int counter) {
            const auto value = QByteArray::number(counter);
            fixture.write(u"proc/stat"_s, "cpu " + value + " 0 0 " + value + "\ncpu0 " + value + " 0 0 " + value + "\n");
        };
        const auto proc = [&](int pid, int start) {
            const auto base = u"proc/%1/"_s.arg(pid);
            fixture.write(base + u"stat"_s, QByteArray::number(pid) + " (fixture) S 1 0 0 0 0 0 0 0 0 0 8 1 0 0 0 0 2 0 "
                          + QByteArray::number(start) + " 4096 8\n");
        };
        system(100);
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1048576 kB\nMemAvailable: 600000 kB\n");
        const auto inode = [&](const QString &relative) {
            struct stat info{};
            ::stat(QFile::encodeName(fixture.dir.filePath(relative)).constData(), &info);
            return info.st_ino;
        };
        ProcessReadTrace trace;
        trace.stat = inode(u"proc/stat"_s);
        trace.meminfo = inode(u"proc/meminfo"_s);
        for (int pid = 20; pid < 24; ++pid) {
            proc(pid, 10);
            fixture.pss(pid, 100 + pid);
            trace.rollups.append(inode(u"proc/%1/smaps_rollup"_s.arg(pid)));
        }
        fixture.app(u"editor"_s, 20, "Editor");
        const auto uid = QByteArray::number(fixture.paths.uid);
        fixture.write(u"proc/20/status"_s, "Tgid:\t20\nPid:\t20\nUid:\t" + uid + '\t' + uid + '\t' + uid + '\t' + uid + '\n');
        fixture.write(u"process-image"_s, "made-up executable");
        QVERIFY(QFile::link(fixture.dir.filePath(u"process-image"_s), fixture.dir.filePath(u"proc/20/exe"_s)));
        processReadTrace = &trace;
        const auto reset = qScopeGuard([] { processReadTrace = nullptr; });
        Window window(fixture.paths);
        stopWhenHidden(window);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        for (const auto page : {Page::Cpu, Page::Memory, Page::Network, Page::Applications}) {
            window.selectPage(page);
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(trace.walks, 0);
        }
        QVERIFY(!window.m_processReader && !window.m_processPage);
        trace.calls.clear();
        trace.freshRollups = 0; // Applications had one fixture rollup of its own.
        window.selectPage(Page::Processes);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(trace.calls.mid(0, 2), QStringList({u"stat"_s, u"meminfo"_s}));
        const int firstPss = trace.calls.indexOf(u"rollup"_s);
        QCOMPARE(trace.calls.mid(2, firstPss - 2).count(u"process"_s), 4);
        QCOMPARE(trace.freshRollups, 4);
        QCOMPARE(window.m_processNames->ownershipReads(), 1u);
        const auto appsReads = window.steadyStateCounters().memoryReadRequests;
        auto *table = window.m_processPage->findChild<QTableView *>();
        QCOMPARE(table->model()->rowCount(), 4);
        QCOMPARE(table->model()->index(0, 3).data().toString(), u"—"_s);
        const auto points = window.m_memoryHistory.size();
        const auto cpuPoints = window.m_cpuHistory.size();
        auto *filter = window.m_processPage->findChild<QLineEdit *>();
        const int readsBeforeFiltering = trace.walks;
        filter->setText(u"22"_s);
        QCOMPARE(table->model()->rowCount(), 1);
        filter->clear();
        QCOMPARE(trace.walks, readsBeforeFiltering);
        const auto tick = [&](int counter) {
            trace.freshRollups = 0;
            system(counter);
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
        };
        tick(110);
        const int firstHalf = trace.freshRollups;
        QVERIFY(firstHalf > 0 && firstHalf < 4);
        QCOMPARE(window.m_processNames->ownershipReads(), 1u);
        QCOMPARE(table->model()->index(0, 3).data().toString(), u"0.0%"_s);
        const auto sweep = window.m_processSweep;
        const auto readCount = trace.walks;
        trace.freshRollups = 0;
        window.activateWindow();
        table->selectRow(0);
        QCOMPARE(table->model()->index(0, 1).data().toString(), u"20"_s);
        table->setFocus();
        QTRY_VERIFY(table->hasFocus());
        QTest::keyClick(table, Qt::Key_Delete);
        const auto confirmation = [&] {
            return window.m_processPage->findChild<QMessageBox *>(u"processConfirmation"_s);
        };
        QTRY_VERIFY(confirmation());
        QSignalSpy actionRefresh(window.m_processPage, &About::ProcessPage::actionRefreshRequested);
        for (auto *button : confirmation()->buttons()) {
            if (confirmation()->buttonRole(button) == QMessageBox::DestructiveRole) {
                button->click();
                break;
            }
        }
        QTRY_COMPARE(actionRefresh.size(), 1);
        QTRY_VERIFY(trace.walks > readCount && !window.m_refreshActive);
        QCOMPARE(trace.freshRollups, 0);
        QCOMPARE(window.m_processSweep, sweep);
        QCOMPARE(table->model()->index(0, 3).data().toString(), u"0.0%"_s);
        QCOMPARE(window.m_cpuHistory.size(), cpuPoints + 1);
        QCOMPARE(window.m_memoryHistory.size(), points + 1);
        QCOMPARE(fixture.sent, (QList{qMakePair(20, SIGKILL)}));

        tick(120);
        QCOMPARE(trace.freshRollups + firstHalf, 4);
        QCOMPARE(window.m_processNames->ownershipReads(), 1u);
        QCOMPARE(window.m_memoryHistory.size(), points + 2);
        QCOMPARE(window.m_cpuHistory.size(), cpuPoints + 2);
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, appsReads);

        proc(22, 15);
        tick(130);
        QCOMPARE(window.m_processNames->ownershipReads(), 2u);
        trace.freshRollups = 0;
        window.hide();
        QVERIFY(!window.m_samplingCadence);
        window.refresh();
        QCOMPARE(trace.freshRollups, 0);
        // The platform's word that nothing is exposed has to come before the
        // window is back, or everything is stopped and read a second time.
        QCoreApplication::processEvents();
        window.show();
        QTRY_VERIFY(!window.m_refreshActive && window.m_samplingCadence);
        QCOMPARE(trace.freshRollups, 4);
        QCOMPARE(window.m_processNames->ownershipReads(), 2u);
        QCOMPARE(table->model()->index(0, 3).data().toString(), u"—"_s);
        tick(140);
        QVERIFY(window.m_memoryHistory.last().breakBefore && window.m_cpuHistory.last().breakBefore);
        trace.freshRollups = 0;
        window.showMinimized();
        QTRY_VERIFY(!window.m_samplingCadence);
        QCoreApplication::processEvents();
        window.showNormal();
        QTRY_VERIFY(!window.m_refreshActive && window.m_samplingCadence);
        QCOMPARE(trace.freshRollups, 4);
        tick(150);
        QVERIFY(window.m_memoryHistory.last().breakBefore && window.m_cpuHistory.last().breakBefore);

        window.m_processSampleTime->monotonic += std::chrono::hours(1); // Increase the observed suspend offset.
        tick(160);
        QCOMPARE(trace.freshRollups, 4);
        QCOMPARE(table->model()->index(0, 3).data().toString(), u"—"_s);
        const auto walks = trace.walks;
        window.selectPage(Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(trace.walks, walks);
        window.selectPage(Page::Processes);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_processNames->ownershipReads(), 3u);
    }

    void networkNavigation()
    {
        using Page = Window::Page;
        Fixture fixture;
        Window window(fixture.paths);
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        QVERIFY(!window.m_networkPage && !window.m_networkWatcher);
        auto *rail = window.findChild<QListWidget *>();
        QCOMPARE(rail->count(), 7);
        auto *item = rail->item(5);
        QCOMPARE(item->data(Qt::AccessibleTextRole).toString(), u"Network"_s);
        QVERIFY(!item->icon().isNull());
        const auto actions = window.actions();
        const auto action = std::ranges::find(actions, QKeySequence("Ctrl+6"), &QAction::shortcut);
        QVERIFY(action != actions.end());

        rail->setCurrentRow(5);
        QCOMPARE(window.m_page, Page::Network);
        auto *page = window.m_networkPage;
        QVERIFY(page);
        QCOMPARE(window.m_pages->currentWidget(), static_cast<QWidget *>(page));
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);

        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        gear->click();
        QVERIFY(window.m_settingsMenu->isVisible());
        // Step 3 adds an independent interval to Network (#99). Keep the
        // Take Screenshot assertion unchanged (#145).
        auto *interval = window.m_settingsMenu->actions().first();
        QVERIFY(interval->menu() && interval->isVisible());
        QVERIFY(window.m_screenshotAction && window.m_screenshotAction->isVisible());
        QTest::keyClick(window.m_settingsMenu, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Applications);
        gear->click();
        QTest::keyClick(window.m_settingsMenu, Qt::Key_6, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Network);
        QVERIFY(!window.m_settingsMenu->isVisible());

        window.selectPage(Page::Memory);
        rail->setFocus();
        QTest::keyClick(rail, Qt::Key_6, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Network);
        QCOMPARE(window.m_networkPage, page);
        QCOMPARE(rail->currentRow(), 5);
        window.selectPage(Page::Cpu);
        QTest::keyClick(&window, Qt::Key_6, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Network);
    }

    void diskNavigation()
    {
        using Page = Window::Page;
        Fixture fixture;
        Window window(fixture.paths);
        window.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.devicesReady() && !window.m_refreshActive);
        // Its graphs record from here on, the page itself waits for a visit.
        QVERIFY(!window.m_diskPage && window.m_diskScanner && !window.m_diskVisit && !window.m_mountNotifier);
        QTest::keyClick(&window, Qt::Key_5, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Disk);
        QVERIFY(window.m_diskPage && window.m_diskScanner);
        QCOMPARE(window.findChild<QListWidget *>()->currentRow(), 4);
        window.findChild<QToolButton *>(u"navigationSettings"_s)->click();
        auto *interval = window.m_settingsMenu->actions().first();
        QVERIFY(interval->menu() && interval->isVisible());
        window.setPageInterval(Page::Disk, Window::PageInterval::FiveSeconds);
        QCOMPARE(window.m_timer->interval(), 5000);
        QCOMPARE(window.pageInterval(Page::Network), Window::PageInterval::TwoSeconds);
        QTest::keyClick(window.m_settingsMenu, Qt::Key_4, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Memory);
        QCOMPARE(window.m_timer->interval(), 2000);
    }

    void diskSampling()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_clockSettings->loaded = {};
        About::RecordGraphs record;
        record.disk = false; // Only its own page.
        w.applySettings({false, Interval::TwoSeconds, record});
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        QVERIFY(!w.m_diskScanner);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        w.selectPage(Page::Disk);
        QVERIFY(!w.m_diskStore.listed());
        QCOMPARE(w.m_diskPage->findChild<QLabel *>(u"diskEmpty"_s)->text(), QString());
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 2);
        const auto id = [&](int i) { return w.m_diskStore.inventory().disks[i].id; };
        const auto *first = w.m_diskStore.series(id(0));
        // The list brings its own reading, not one interval later.
        QTRY_VERIFY_WITH_TIMEOUT(first->counters, 400);
        f.work(u"sda"_s, 5000);
        QTRY_VERIFY(first->rates && first->rates->readBytesPerSecond > 0);
        QVERIFY(w.m_diskPage->findChild<QLabel *>(u"diskReadValue"_s)->accessibleName().endsWith(u"MB/s"_s));
        QVERIFY(first->history.size() >= 1 && w.m_diskStore.series(id(1))->rates);

        // A new disk, then one that goes. The other graph stays.
        const auto points = first->history.size();
        f.disk(u"sdc"_s);
        w.scanDisks();
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 3);
        QTRY_VERIFY(w.m_diskStore.series(id(2))->counters);
        w.m_diskPage->select(id(2));
        f.remove(u"sdc"_s);
        w.scanDisks();
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 2);
        QCOMPARE(w.m_diskStore.selected()->id, id(0));
        first = w.m_diskStore.series(id(0));
        QTRY_VERIFY(first->history.size() > points);
        QVERIFY(!w.m_diskPage->grab().isNull());

        // Leaving stops the readings. The next visit starts after a gap.
        w.selectPage(Page::Applications);
        QTRY_VERIFY(!w.m_refreshActive);
        QVERIFY(!w.recordDisk() && !w.m_diskNotifier);
        const auto left = first->history.size();
        const auto last = first->history.last().timeMs;
        QTest::qWait(700);
        QCOMPARE(first->history.size(), left);
        w.selectPage(Page::Disk);
        QTRY_VERIFY(first->history.last().timeMs > last);
        const auto gap = [&] {
            for (int i = 0; i < first->history.size(); ++i)
                if (first->history[i].timeMs > last)
                    return first->history[i].breakBefore;
            return false;
        };
        QVERIFY(gap());

        // Paused keeps what is shown.
        w.setPageInterval(Page::Disk, Interval::Paused);
        QTRY_VERIFY(!w.m_refreshActive);
        const auto paused = first->history.size();
        QTest::qWait(700);
        QCOMPARE(first->history.size(), paused);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        QTRY_VERIFY(first->history.size() > paused);
        // Also when it was too short for the time alone to show it.
        const auto points2 = first->history.size();
        w.setPageInterval(Page::Disk, Interval::Paused);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        QTRY_COMPARE(first->history.size(), points2 + 1);
        QVERIFY(first->history.last().breakBefore);
        QTRY_COMPARE(first->history.size(), points2 + 2);
        QVERIFY(!first->history.last().breakBefore);

        // Hidden
        w.hide();
        QTRY_VERIFY(!w.recordDisk() && !w.m_refreshActive);
        const auto hidden = first->history.size();
        QTest::qWait(700);
        QCOMPARE(first->history.size(), hidden);
        w.show();
        QTRY_VERIFY(first->history.size() > hidden);
    }

    // Mounts, how full they are and the temperature, for what's shown.
    void diskMounts()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        auto mount = [&, lines = QByteArray(), id = 20](const QString &name, const QByteArray &where) mutable {
            const auto folder = QFileInfo(f.paths.path(u"sys/block/"_s + name)).canonicalFilePath();
            const int minor = name.back().unicode();
            QVERIFY(QDir().mkpath(f.paths.path(u"sys/dev/block"_s)));
            const auto link = f.paths.path(u"sys/dev/block/8:%1"_s.arg(minor));
            if (!QFileInfo::exists(link))
                QVERIFY(QFile::link(folder, link));
            ++id;
            lines += QByteArray::number(id) + (id == 21 ? " 1 8:" : " 21 8:") + QByteArray::number(minor) + " / " + where + " rw - ext4 /dev/x rw\n";
            f.write(u"proc/self/mountinfo"_s, lines);
        };
        mount(u"sdb"_s, "/");
        std::mutex mutex;
        QByteArrayList asked;
        const auto questions = [&] { const std::scoped_lock lock(mutex); return asked; };
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.space = [&](const QByteArray &path) {
                const std::scoped_lock lock(mutex);
                asked << path;
                return std::optional(About::DiskSpace{4096, 1024, 3072});
            };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        w.selectPage(Page::Disk);
        // The system disk comes first and is the one that opens.
        QTRY_VERIFY(w.m_diskStore.selected());
        QCOMPARE(w.m_diskStore.selected()->kernelName, "sdb");
        const auto text = [&](const char *name) {
            const auto *label = w.m_diskPage->findChild<QLabel *>(QLatin1StringView(name));
            return label ? label->accessibleName() : QString(); // Rows come with the first mounts.
        };
        QTRY_COMPARE(text("diskSystemValue"), u"Yes"_s);
        QTRY_COMPARE(text("diskVolumeText"), u"1.0 KB of 4.0 KB (25%)"_s);
        QCOMPARE(text("diskVolumeName"), u"/"_s);
        QCOMPARE(questions(), QByteArrayList{"/"});

        // Only the disk that's shown is asked, and a change is seen without waiting.
        mount(u"sda"_s, "/data");
        w.lookAtDisks();
        QTRY_COMPARE(questions().size(), 2);
        QCOMPARE(questions().last(), "/");
        w.m_diskPage->selectAll();
        QTRY_VERIFY(questions().contains("/data"));
        const auto *table = w.m_diskPage->findChild<QTreeView *>(u"diskOverview"_s)->model();
        QTRY_COMPARE(table->index(1, 5).data().toString(), u"/data"_s);

        // Every ten seconds, not on every reading.
        QTRY_VERIFY(!w.m_refreshActive);
        QTest::qWait(700);
        const auto before = questions().size();
        QTest::qWait(700);
        QCOMPARE(questions().size(), before);
        w.m_diskLastLook -= 10000;
        QTRY_COMPARE(questions().size(), before + 2);

        // Away or paused: silence, also when something is mounted.
        w.selectPage(Page::Applications);
        QTRY_VERIFY(!w.m_refreshActive && !w.m_mountNotifier);
        w.m_diskLastLook -= 20000;
        w.lookAtDisks();
        QTest::qWait(300);
        QCOMPARE(questions().size(), before + 2);
        w.selectPage(Page::Disk);
        QTRY_VERIFY(questions().size() > before + 2);
        QTRY_VERIFY(!w.m_refreshActive);
        QTest::qWait(100);
        w.setPageInterval(Page::Disk, Interval::Paused);
        QTest::qWait(100);
        const auto paused = questions().size();
        w.lookAtDisks();
        QTest::qWait(300);
        QCOMPARE(questions().size(), paused);
        QCOMPARE(table->index(1, 5).data().toString(), u"/data"_s); // Still shown.
    }

    // An answer that was asked for before a pause or on another visit.
    void diskLateAnswers_data()
    {
        QTest::addColumn<int>("change");
        QTest::newRow("pause") << 0;
        QTest::newRow("another page") << 1;
        QTest::newRow("all disks") << 2;
    }

    void diskLateAnswers()
    {
        QFETCH(int, change);
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        QVERIFY(QDir().mkpath(f.paths.path(u"sys/dev/block"_s)));
        QVERIFY(QFile::link(QFileInfo(f.paths.path(u"sys/block/sda"_s)).canonicalFilePath(), f.paths.path(u"sys/dev/block/8:1"_s)));
        f.write(u"proc/self/mountinfo"_s, "21 1 8:1 / / rw - ext4 /dev/x rw\n");
        QSemaphore started, answer;
        std::atomic<int> used = 73;
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.space = [&](const QByteArray &) {
                const auto now = quint64(used.load());
                started.release();
                answer.tryAcquire(1, 5000);
                return std::optional(About::DiskSpace{100, now, 100 - now});
            };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        const auto release = qScopeGuard([&] { answer.release(100); });
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        w.selectPage(Page::Disk);
        const auto percent = [&]() -> std::optional<int> {
            const auto &volumes = w.m_diskStore.details(w.m_diskStore.inventory().disks[0].id).volumes;
            return volumes && !volumes->isEmpty() ? volumes->front().percent() : std::nullopt;
        };
        const auto asked = [&] { return QTest::qWaitFor([&] { return started.tryAcquire(); }, 3000); };
        QVERIFY(asked());
        used = 20; // From the next call on.
        if (change == 0) {
            w.setPageInterval(Page::Disk, Interval::Paused);
            w.setPageInterval(Page::Disk, Interval::HalfSecond);
        } else if (change == 1) {
            w.selectPage(Page::Memory);
            w.selectPage(Page::Disk);
        } else {
            w.m_diskPage->selectAll();
            w.m_diskPage->select(w.m_diskStore.inventory().disks[0].id);
        }
        answer.release(); // The old call returns with 73.
        QVERIFY(asked());
        QTest::qWait(60);
        QVERIFY(!percent());
        answer.release();
        QTRY_COMPARE(percent(), 20);
    }

    // A scan can end after the pause. The page stays as it was, and catches up.
    void diskPausedLists()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        QSemaphore started, go;
        std::atomic<bool> hold = false;
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.model = [&](const QString &) {
                if (hold.exchange(false)) {
                    started.release();
                    go.tryAcquire(1, 5000);
                }
                return u"Disk"_s;
            };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        w.selectPage(Page::Disk);
        const auto span = [&] { return w.m_diskPage->findChild<QLabel *>(u"diskSpan"_s)->text(); };
        QTRY_VERIFY(w.m_diskStore.selected() && w.m_diskStore.selected()->counting == true);
        const auto normal = span();
        hold = true;
        w.scanDisks();
        QVERIFY(QTest::qWaitFor([&] { return started.tryAcquire(); }, 3000));
        f.write(u"sys/block/sda/queue/iostats"_s, "0\n");
        f.remove(u"sdb"_s);
        w.setPageInterval(Page::Disk, Interval::Paused);
        go.release();
        QTest::qWait(150);
        QCOMPARE(span(), normal);
        QCOMPARE(w.m_diskStore.inventory().disks.size(), 2);
        w.setPageInterval(Page::Disk, Interval::HalfSecond);
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 1);
        QTRY_VERIFY(span() != normal);
    }

    // On other pages and hidden: every disk's graph, and nothing else.
    void diskBackground()
    {
        using Page = Window::Page;
        using Kind = Window::SampleKind;
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Applications);
        r.tick(3);
        QVERIFY(!w.m_diskPage && r.points()[4] == 2 && r.disk()->rates);
        QCOMPARE(r.diskWatches, 1);
        // Both in one task, for the disks alone without the network.
        r.tasks.clear();
        r.tick();
        QCOMPARE(r.tasks, (QList<Kind>{Kind::Regular, Kind::GpuHistory, Kind::NetworkHistory}));
        r.flip(&About::RecordGraphs::network, false);
        settleSamples(w);
        r.tasks.clear();
        r.tick();
        QCOMPARE(r.tasks, (QList<Kind>{Kind::Regular, Kind::GpuHistory, Kind::DiskHistory}));
        // A tick that comes early counts too, as for the other graphs.
        auto counts = r.points();
        r.tick(3, 1500);
        QCOMPARE(r.points(), RecordFixture::plus(counts, {3, 3, 0, 3, 3}));
        // A slower one doesn't hold back the other, whichever it is.
        r.flip(&About::RecordGraphs::network, true);
        r.tick(2);
        for (auto page : {Page::Network, Page::Disk}) {
            w.setPageInterval(page, Window::PageInterval::FiveSeconds);
            const int fast = page == Page::Network ? 4 : 2, slow = 6 - fast;
            r.tick(3);
            const auto points = r.points();
            r.tick(6);
            QCOMPARE(r.points()[fast], points[fast] + 6);
            QCOMPARE(r.points()[slow], points[slow] + 2);
            QCOMPARE(r.disk()->history.last().cadenceMs, page == Page::Disk ? 5000 : 2000);
            QCOMPARE(w.m_networkStore.series(2)->history.last().cadenceMs, page == Page::Disk ? 2000 : 5000);
            w.setPageInterval(page, Window::PageInterval::Inherit);
            r.tick(2);
        }
        QCOMPARE(r.gaps(), QList({0, 0, 1, 0, 0})); // From its switch.
        // Paused from here it stops at once, and leaves one gap.
        w.setPageInterval(Page::Disk, Window::PageInterval::Paused);
        QVERIFY(!w.m_graphs.disk && w.m_graphs.network);
        counts = r.points();
        r.tick(2);
        QCOMPARE(r.points(), RecordFixture::plus(counts, {2, 2, 2, 2, 0}));
        w.setPageInterval(Page::Disk, Window::PageInterval::Inherit);
        QCOMPARE(r.diskWatches, 2);
        r.tick(3);
        QCOMPARE(r.gaps(), QList({0, 0, 1, 0, 1}));
        // No page, no mounts, no sizes, and no scans by the clock.
        const int scans = r.scans;
        w.m_diskLastScan -= 60000;
        w.m_diskLastLook -= 60000;
        r.tick(3);
        QCOMPARE(r.scans, scans);
        QVERIFY(!w.m_mountNotifier && !w.m_diskVisit);
        // A disk that fails is looked for, also here.
        const auto stat = u"sys/devices/pci0000:00/0000:09:00.0/block/sda/stat"_s;
        r.f.file(stat, "");
        w.refresh();
        settleSamples(w);
        QVERIFY(r.scans > scans);
        r.tick(3);
        QCOMPARE(r.gaps()[4], 2);
        // Straight to its page: the graph is there before any new reading.
        const auto points = r.points()[4];
        w.selectPage(Page::Disk);
        QVERIFY(w.m_diskPage && r.points()[4] == points && w.m_diskNotifier == nullptr);
        QVERIFY(w.m_diskPage->findChild<QLabel *>(u"diskReadValue"_s)->accessibleName() != u"—"_s);
        settleSamples(w);
        QCOMPARE(r.diskWatches, 2); // It went on.
        // Off on its own page: goes on there, and stops with the page.
        r.flip(&About::RecordGraphs::disk, false);
        settleSamples(w);
        const auto here = r.points()[4];
        r.tick(2);
        QCOMPARE(r.points()[4], here + 2);
        QCOMPARE(r.gaps()[4], 2);
        w.hide();
        r.tick(2);
        QCOMPARE(r.points()[4], here + 2);
        QVERIFY(!w.recordDisk());
    }

    // A background reading that is overtaken by a switch.
    void diskInFlight()
    {
        using Page = Window::Page;
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Applications);
        r.tick(3);
        const auto stat = u"sys/devices/pci0000:00/0000:09:00.0/block/sda/stat"_s;
        const auto much = r.f.now.count() / 1000000 + 100000000; // Far beyond advance().
        const auto work = [&] {
            const auto v = QByteArray::number(much);
            r.f.file(stat, v + " 0 " + v + " 0 " + v + " 0 " + v + " 0 0 " + v + " 0\n");
        };
        // Off and on again: what was read before must not become the baseline,
        // or the pause would count.
        const int points = r.points()[4];
        r.advance();
        w.refresh();
        for (int i = 0; i < 8 && !w.m_diskHistoryActive; ++i) {
            w.m_watcher.waitForFinished();
            QCoreApplication::sendPostedEvents(&w.m_watcher);
        }
        QVERIFY(w.m_diskHistoryActive);
        w.m_watcher.waitForFinished();
        r.flip(&About::RecordGraphs::disk, false);
        work();
        r.flip(&About::RecordGraphs::disk, true);
        settleSamples(w);
        QCoreApplication::sendPostedEvents(&w, QEvent::MetaCall);
        r.advance();
        work();
        w.refresh();
        settleSamples(w);
        QCOMPARE(r.points()[4], points); // Only the new baseline.
        r.advance();
        work();
        w.refresh();
        settleSamples(w);
        QCOMPARE(r.points()[4], points + 1);
        QCOMPARE(r.disk()->rates->readBytesPerSecond, 0.);

        // The network is switched off before their common task even starts, one
        // with a new list of disks. Neither the list nor the reading gets lost.
        r.f.file(u"sys/devices/pci0000:00/0000:09:00.0/block/sda/diskseq"_s, "2\n");
        w.scanDisks();
        QCoreApplication::sendPostedEvents(&w, QEvent::MetaCall);
        QVERIFY(w.m_disksPending && !r.disk()->counters);
        r.advance();
        w.refresh();
        auto *pool = QThreadPool::globalInstance();
        QSemaphore blocked, go;
        const int threads = pool->maxThreadCount();
        // None may still be waking up when these are gone, or it waits for good.
        const auto leave = qScopeGuard([&] { go.release(threads); pool->waitForDone(); });
        for (int i = 0; i < 8 && !w.m_diskHistoryActive; ++i) {
            w.m_watcher.waitForFinished();
            for (int n = 0; n < threads; ++n)
                pool->start([&] { blocked.release(); go.acquire(); });
            blocked.acquire(threads);
            QCoreApplication::sendPostedEvents(&w.m_watcher);
            if (w.m_diskHistoryActive) {
                QVERIFY(w.m_networkHistoryActive && !w.m_disksPending);
                r.flip(&About::RecordGraphs::network, false);
            }
            go.release(threads);
        }
        QVERIFY(w.m_stop.stop_requested());
        settleSamples(w);
        QVERIFY(r.disk()->counters);
        r.tick(3);
        QCOMPARE(r.points()[4], 3);
    }

    // Off or paused before the task has even started: the disks aren't read.
    void diskStopped_data()
    {
        QTest::addColumn<bool>("pause");
        QTest::addColumn<bool>("alone");
        QTest::newRow("off") << false << false;
        QTest::newRow("off, alone") << false << true;
        QTest::newRow("paused") << true << false;
        QTest::newRow("paused, alone") << true << true;
    }

    void diskStopped()
    {
        using Page = Window::Page;
        QFETCH(bool, pause);
        QFETCH(bool, alone);
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.set({true, true, true, !alone, true, true});
        r.open(Page::Applications);
        r.tick(3);
        const auto folder = u"sys/devices/pci0000:00/0000:09:00.0/block/sda/"_s;
        r.trace.files.clear();
        r.tick();
        QVERIFY(r.read(folder + u"stat"_s));
        // With a list the worker hasn't seen yet.
        r.f.file(folder + u"diskseq"_s, "2\n");
        w.scanDisks();
        QCoreApplication::sendPostedEvents(&w, QEvent::MetaCall);
        QVERIFY(w.m_disksPending);
        const auto points = r.points();
        r.advance();
        w.refresh();
        auto *pool = QThreadPool::globalInstance();
        QSemaphore blocked, go;
        const int threads = pool->maxThreadCount();
        // None may still be waking up when these are gone, or it waits for good.
        const auto leave = qScopeGuard([&] { go.release(threads); pool->waitForDone(); });
        for (int i = 0; i < 8 && !w.m_diskHistoryActive; ++i) {
            w.m_watcher.waitForFinished();
            for (int n = 0; n < threads; ++n)
                pool->start([&] { blocked.release(); go.acquire(); });
            blocked.acquire(threads);
            QCoreApplication::sendPostedEvents(&w.m_watcher);
            if (w.m_diskHistoryActive) {
                QVERIFY(!w.m_disksPending);
                r.trace.files.clear();
                if (pause)
                    w.setPageInterval(Page::Disk, Window::PageInterval::Paused);
                else
                    r.flip(&About::RecordGraphs::disk, false);
            }
            go.release(threads);
        }
        settleSamples(w);
        QVERIFY(!r.read(folder + u"stat"_s) && !r.read(folder + u"diskseq"_s));
        QVERIFY(w.m_disksPending); // Still to be handed over.
        if (!alone) // The network goes on.
            QCOMPARE(r.points()[2], points[2] + 1);
        if (pause)
            w.setPageInterval(Page::Disk, Window::PageInterval::Inherit);
        else
            r.flip(&About::RecordGraphs::disk, true);
        r.tick(3);
        QCOMPARE(r.points()[4], 2);
    }

    // The same for the page's own reading, which goes on for the other graphs
    // after hiding.
    void diskStoppedPage_data()
    {
        QTest::addColumn<int>("how");
        QTest::newRow("only hidden") << 0;
        QTest::newRow("off, then hidden") << 1;
        QTest::newRow("hidden, then off") << 2;
        QTest::newRow("paused, then hidden") << 3;
    }

    void diskStoppedPage()
    {
        using Page = Window::Page;
        QFETCH(int, how);
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Disk);
        r.tick(3);
        if (how == 1)
            r.flip(&About::RecordGraphs::disk, false);
        const auto folder = u"sys/devices/pci0000:00/0000:09:00.0/block/sda/"_s;
        w.m_disksPending = true;
        const auto points = r.points();
        r.advance();
        auto *pool = QThreadPool::globalInstance();
        QSemaphore blocked, go;
        const int threads = pool->maxThreadCount();
        // None may still be waking up when these are gone, or it waits for good.
        const auto leave = qScopeGuard([&] { go.release(threads); pool->waitForDone(); });
        for (int n = 0; n < threads; ++n)
            pool->start([&] { blocked.release(); go.acquire(); });
        blocked.acquire(threads);
        r.trace.files.clear();
        w.refresh();
        QVERIFY(w.m_refreshActive && !w.m_disksPending);
        if (how == 3)
            w.setPageInterval(Page::Disk, Window::PageInterval::Paused);
        w.hide();
        if (how == 2)
            r.flip(&About::RecordGraphs::disk, false);
        QCOMPARE(w.recordDisk(), how == 0);
        go.release(threads);
        settleSamples(w);
        QCOMPARE(r.read(folder + u"stat"_s), how == 0);
        QCOMPARE(w.m_disksPending, how != 0);
        QCOMPARE(r.points()[4], points[4] + (how == 0));
        if (how != 3) // Paused cancels that reading, the background goes on.
            QCOMPARE(r.points()[0], points[0] + 1);
        // And it starts again as if nothing had happened.
        if (how == 3)
            w.setPageInterval(Page::Disk, Window::PageInterval::Inherit);
        else
            r.flip(&About::RecordGraphs::disk, true);
        const int now = r.points()[4];
        r.tick(4);
        QVERIFY(r.points()[4] >= now + 3);
    }

    // Values that are too old go, also when neither a disk nor the worker
    // answers. Paused shows what it had.
    void diskExpiry_data()
    {
        QTest::addColumn<int>("how");
        QTest::newRow("shown") << 0;
        QTest::newRow("paused") << 1;
        QTest::newRow("another page") << 2;
        QTest::newRow("another disk") << 3;
        QTest::newRow("hidden") << 4;
    }

    void diskExpiry()
    {
        using Page = Window::Page;
        QFETCH(int, how);
        RecordFixture r; // Its scanner never finds anything out.
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Disk);
        r.tick(2);
        const auto id = w.m_diskStore.inventory().disks[0].id;
        const auto set = [&](qint64 age) {
            About::DiskDetails details;
            About::DiskVolume volume;
            volume.name = volume.path = u"/data"_s;
            volume.space = About::DiskSpace{100, 73, 27};
            volume.spaceTimeMs = About::cpuHistoryTimeMs() - age;
            details.volumes = {volume};
            details.temperature = About::DiskTemperature{85, {}, {}, volume.spaceTimeMs};
            w.m_diskPage->setDetails({{id, details}});
            w.expireDiskDetails(); // As after every finding.
        };
        const auto text = [&](const char *name) { return w.m_diskPage->findChild<QLabel *>(QLatin1StringView(name))->accessibleName(); };
        const auto shown = [&] { return text("diskVolumeText").contains(u"73%"_s) && text("diskTemperatureValue").contains(u"85"_s); };
        const auto gone = [&] { return !text("diskVolumeText").contains(u"73%"_s) && !text("diskTemperatureValue").contains(u"85"_s); };
        QThreadPool::globalInstance()->waitForDone();
        if (how == 0) {
            set(29500);
            QVERIFY(shown() && w.m_diskDetailsTimer->isActive());
            QTest::qWait(300);
            QVERIFY(shown());
            QTRY_VERIFY_WITH_TIMEOUT(gone(), 600);
            QVERIFY(!w.m_diskDetailsTimer->isActive());
            QCOMPARE(text("diskVolumeName"), u"/data"_s);
            return;
        }
        set(29900);
        QVERIFY(shown());
        if (how == 1)
            w.setPageInterval(Page::Disk, Window::PageInterval::Paused);
        else if (how == 2)
            w.selectPage(Page::Memory);
        else if (how == 3)
            w.m_diskPage->selectAll(); // The only disk, so this does nothing.
        else
            w.hide();
        settleSamples(w);
        QVERIFY(how == 3 || !w.m_diskDetailsTimer->isActive());
        if (how != 3) {
            QTest::qWait(200);
            QVERIFY(shown()); // Nobody touched it.
        }
        // Back, and before any reading or finding.
        if (how == 1) {
            w.setPageInterval(Page::Disk, Window::PageInterval::Inherit);
        } else if (how == 2) {
            w.selectPage(Page::Disk);
        } else if (how == 3) {
            w.m_diskDetailsTimer->stop();
            QTest::qWait(200);
            Q_EMIT w.m_diskPage->selectionChanged();
        } else {
            QTRY_VERIFY(!w.windowHandle()->isExposed());
            w.show();
            QTRY_VERIFY(w.m_visibleSampling);
        }
        QVERIFY(gone());
        QCOMPARE(text("diskVolumeName"), u"/data"_s);
        settleSamples(w);
    }

    // An answer for the old list of disks that waits behind the new list. A
    // filesystem on two disks has just lost one of them.
    void diskOldList()
    {
        using Page = Window::Page;
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        const auto stack = u"sys/devices/virtual/block/dm-0"_s;
        QVERIFY(QDir().mkpath(f.paths.path(stack + u"/slaves"_s)) && QDir().mkpath(f.paths.path(u"sys/dev/block"_s)));
        for (const auto &name : {u"sda"_s, u"sdb"_s})
            QVERIFY(QFile::link(QFileInfo(f.paths.path(u"sys/block/"_s + name)).canonicalFilePath(), f.paths.path(stack + u"/slaves/"_s + name)));
        QVERIFY(QFile::link(f.paths.path(stack), f.paths.path(u"sys/dev/block/253:0"_s)));
        const QByteArray mounts("21 1 0:2 / / rw - tmpfs t rw\n22 21 253:0 / /raid rw - ext4 /dev/x rw\n");
        const auto list = f.paths.path(u"proc/self/mountinfo"_s);
        f.write(u"proc/self/mountinfo"_s, mounts);
        std::atomic<int> used = 73, asked = 0;
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.space = [&](const QByteArray &) {
                ++asked;
                return std::optional(About::DiskSpace{100, quint64(used), quint64(100 - used)});
            };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.selectPage(Page::Disk);
        const auto raid = [&]() -> std::optional<About::DiskVolume> {
            const auto &disks = w.m_diskStore.inventory().disks;
            const auto volumes = disks.isEmpty() ? std::nullopt : w.m_diskStore.details(disks[0].id).volumes;
            return volumes && !volumes->isEmpty() ? std::optional(volumes->front()) : std::nullopt;
        };
        QTRY_VERIFY(raid() && raid()->percent() == 73);
        settleSamples(w);
        QTest::qWait(60);
        // While the window is busy, a list arrives, then the answer of a look,
        // then another list. It handles both lists first, and the answer is
        // still for the disks from before.
        const int before = asked;
        const auto visit = w.m_diskVisit;
        used = 55;
        f.disk(u"sdc"_s);
        w.scanDisks();
        w.lookAtDisks();
        for (int i = 0; i < 200 && asked == before; ++i)
            QTest::qSleep(5);
        QCOMPARE(asked.load(), before + 1);
        QTest::qSleep(60);
        f.remove(u"sdb"_s);
        w.scanDisks();
        QTest::qSleep(100);
        const int then = asked;
        // The look for the new list can't even read the mounts for now.
        QVERIFY(QFile::remove(list));
        QCOMPARE(::mkfifo(QFile::encodeName(list).constData(), 0600), 0);
        int writer = -1;
        const auto answer = [&](const QByteArray &text) {
            if (writer < 0)
                writer = ::open(QFile::encodeName(list).constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
            return ::write(writer, text.constData(), size_t(text.size())) == text.size();
        };
        const auto release = qScopeGuard([&] {
            answer(mounts);
            QTest::qSleep(30);
            ::close(writer);
        });
        QTRY_VERIFY(w.m_diskStore.inventory().disks.size() == 2 && w.m_diskStore.inventory().disks[1].kernelName == "sdc");
        QTest::qWait(150);
        QCOMPARE(asked.load(), then);
        QCOMPARE(w.m_diskVisit, visit);
        QVERIFY(raid());
        QVERIFY(!raid()->space);
        QVERIFY(!w.m_diskPage->findChild<QLabel *>(u"diskVolumeText"_s)->accessibleName().contains(u'%'));
    }

    // Other disks come and go. The one that's shown isn't asked any sooner.
    void diskOthers()
    {
        using Page = Window::Page;
        DiskFixture f;
        f.disk(u"sda"_s);
        const auto sensor = u"sys/devices/pci0000:00/0000:01:00.0/hwmon/hwmon3/"_s; // The first one's place.
        f.write(sensor + u"name"_s, "drivetemp\n");
        f.write(sensor + u"temp1_input"_s, "33000\n");
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.selectPage(Page::Disk);
        QTRY_VERIFY(w.m_diskStore.selected());
        const auto id = w.m_diskStore.selected()->id;
        const auto heat = [&] { return w.m_diskStore.details(id).temperature; };
        QTRY_VERIFY(heat());
        QCOMPARE(heat()->celsius, 33);
        const auto visit = w.m_diskVisit;
        for (int round = 0; round < 3; ++round) {
            f.write(sensor + u"temp1_input"_s, QByteArray::number(40000 + round * 1000) + '\n');
            f.disk(u"sdb"_s);
            w.scanDisks();
            QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 2);
            QTest::qWait(80);
            QCOMPARE(heat()->celsius, 33);
            f.remove(u"sdb"_s);
            w.scanDisks();
            QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 1);
            QTest::qWait(80);
            QCOMPARE(heat()->celsius, 33);
        }
        QCOMPARE(w.m_diskVisit, visit);
        // Another one is shown because this one is gone: that is a new visit.
        f.disk(u"sdb"_s);
        w.scanDisks();
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 2);
        f.remove(u"sda"_s);
        w.scanDisks();
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 1);
        QCOMPARE(w.m_diskVisit, visit + 1);
    }

    // Plugged in after the first scan would have ended, before anybody listens.
    void diskHandoff()
    {
        DiskFixture f;
        f.disk(u"sda"_s);
        std::atomic<int> scans = 0;
        Window w(f.paths);
        w.m_makeDiskWatcher = [&] {
            QTest::qSleep(150);
            f.disk(u"sdb"_s);
            return std::unique_ptr<About::DiskWatcher>{};
        };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.model = [&](const QString &) { ++scans; return u"Disk"_s; };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        w.show();
        QTRY_VERIFY(w.devicesReady() && w.m_diskStore.listed());
        QTRY_COMPARE(w.m_diskStore.inventory().disks.size(), 2);
        QTest::qWait(60);
        QCOMPARE(scans.load(), 2); // One scan of two disks.
    }

    // Trying again ends with the recording, whatever ended it.
    void diskRetries_data()
    {
        QTest::addColumn<int>("how");
        QTest::newRow("nothing") << 0;
        QTest::newRow("off") << 1;
        QTest::newRow("paused") << 2;
        QTest::newRow("hidden") << 3;
        QTest::newRow("closed") << 4;
    }

    void diskRetries()
    {
        using Page = Window::Page;
        QFETCH(int, how);
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        f.write(u"sys/block/sdb/diskseq"_s, "?\n"); // Can't be identified for now.
        std::atomic<int> reads = 0;
        Window w(f.paths);
        w.m_clockSettings->loaded = {};
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.queue = [&](const QByteArray &, const char *) { ++reads; return std::optional<QByteArray>("1"); };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        w.applySettings({});
        w.show();
        QTRY_VERIFY(w.devicesReady() && w.m_diskStore.inventory().disks.size() == 1);
        QTRY_COMPARE(reads.load(), 2);
        QTest::qWait(50);
        auto settings = w.settings();
        if (how == 1) {
            settings.record.disk = false;
            w.applySettings(settings);
        } else if (how == 2) {
            w.setPageInterval(Page::Disk, Window::PageInterval::Paused);
        } else if (how == 3) {
            settings.record.hidden = false;
            w.applySettings(settings);
            w.hide();
        } else if (how == 4) {
            w.close();
        }
        f.write(u"sys/block/sdb/diskseq"_s, "9\n");
        QTest::qWait(1300);
        QCOMPARE(reads.load() > 2, how == 0);
        QCOMPARE(w.m_diskStore.inventory().disks.size(), how == 0 ? 2 : 1);
        if (how == 0)
            return;
        // A new start looks again at once.
        if (how == 1) {
            settings.record.disk = true;
            w.applySettings(settings);
        } else if (how == 2) {
            w.setPageInterval(Page::Disk, Window::PageInterval::Inherit);
        } else {
            w.show();
        }
        QTRY_COMPARE_WITH_TIMEOUT(w.m_diskStore.inventory().disks.size(), 2, 900);
    }

    // Disk is the only graph, and there is no disk: no timer, but somebody
    // who notices the first one.
    void diskNone()
    {
        using Page = Window::Page;
        RecordFixture r;
        auto &w = r.w;
        auto record = NothingRecords;
        record.disk = true;
        w.applySettings({false, Window::PageInterval::TwoSeconds, record});
        r.open(Page::Applications);
        r.tick(3);
        const auto events = [&] {
            for (int i = 0; i < 3; ++i)
                QCoreApplication::sendPostedEvents(&w, QEvent::MetaCall);
            settleSamples(w);
        };
        w.hide();
        r.tick(2);
        QVERIFY(w.recording() && w.m_timer->isActive());
        const auto link = r.f.paths.path(u"sys/block/sda"_s);
        const auto target = QFileInfo(link).canonicalFilePath();
        for (int round = 0; round < 2; ++round) {
            QVERIFY(QFile::remove(link));
            w.scanDisks();
            events();
            QVERIFY(w.m_diskStore.inventory().disks.isEmpty() && w.m_diskStore.listed());
            QVERIFY(!w.recording() && !w.m_timer->isActive());
            QVERIFY(w.watchDisks() && w.m_graphs.diskWatch);
            QCOMPARE(r.diskWatches, 1);
            r.tasks.clear();
            r.tick(2);
            QVERIFY(r.tasks.isEmpty());
            QVERIFY(QFile::link(target, link));
            w.scanDisks(); // As its event does.
            events();
            QVERIFY(w.recording() && w.m_timer->isActive());
            r.tick(3);
            QVERIFY(r.points()[4] >= 2);
        }
        // Another graph keeps the timer going without any disk.
        QVERIFY(QFile::remove(link));
        r.flip(&About::RecordGraphs::memory, true);
        w.scanDisks();
        events();
        QVERIFY(w.recording() && w.m_timer->isActive());
        r.flip(&About::RecordGraphs::memory, false);
        QVERIFY(!w.recording());
        r.flip(&About::RecordGraphs::disk, false);
        QVERIFY(!w.watchDisks());
        const int scans = r.scans;
        w.scanDisks();
        QCOMPARE(r.scans, scans);
    }

    // While the page is closed nobody checks whether a size is still right.
    void diskReturn_data()
    {
        QTest::addColumn<bool>("pause");
        QTest::addColumn<bool>("mounted");
        QTest::newRow("page") << false << false;
        QTest::newRow("page, mounted") << false << true;
        QTest::newRow("pause") << true << false;
        QTest::newRow("pause, mounted") << true << true;
    }

    void diskReturn()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        QFETCH(bool, pause);
        QFETCH(bool, mounted);
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        QVERIFY(QDir().mkpath(f.paths.path(u"sys/dev/block"_s)));
        QVERIFY(QFile::link(QFileInfo(f.paths.path(u"sys/block/sda"_s)).canonicalFilePath(), f.paths.path(u"sys/dev/block/8:1"_s)));
        f.write(u"proc/self/mountinfo"_s, "21 1 8:1 / / rw - ext4 /dev/x rw\n");
        QSemaphore go;
        std::atomic<bool> hold = false;
        std::atomic<int> used = 73;
        std::atomic<quint64> identity = 1;
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.space = [&](const QByteArray &) { return std::optional(About::DiskSpace{100, quint64(used), quint64(100 - used)}); };
            sources.mountIdentity = [&](const QByteArray &) {
                if (hold)
                    go.tryAcquire(1, 5000);
                return identity.load();
            };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        const auto release = qScopeGuard([&] { hold = false; go.release(100); });
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.selectPage(Page::Disk);
        const auto shown = [&] {
            const auto *label = w.m_diskPage->findChild<QLabel *>(u"diskVolumeText"_s);
            return label ? label->accessibleName() : QString();
        };
        QTRY_VERIFY(shown().contains(u"73%"_s));
        pause ? w.setPageInterval(Page::Disk, Interval::Paused) : w.selectPage(Page::Memory);
        QTRY_VERIFY(!w.m_mountNotifier && !w.m_refreshActive);
        hold = true;
        used = 20;
        if (mounted) {
            identity = 2;
            w.m_mountWatch = About::DiskMountWatch(); // As if the kernel had said so.
        }
        QVERIFY(shown().contains(u"73%"_s)); // Paused stays as it is.
        pause ? w.setPageInterval(Page::Disk, Interval::Inherit) : w.selectPage(Page::Disk);
        // At once: nothing flickers when nothing was mounted.
        QCOMPARE(shown().contains(u"73%"_s), !mounted);
        QTest::qWait(150);
        QCOMPARE(shown().contains(u"73%"_s), !mounted);
        QVERIFY(w.m_diskPage->findChild<QLabel *>(u"diskVolumeName"_s)->isVisible());
        w.m_diskPage->selectAll();
        const auto *table = w.m_diskPage->findChild<QTreeView *>(u"diskOverview"_s)->model();
        const auto fullest = [&] { return table->index(0, 5).data(Qt::AccessibleTextRole).toString(); };
        QCOMPARE(fullest(), mounted ? u"—"_s : u"/, 73% full"_s);
        hold = false;
        go.release(100);
        QTRY_COMPARE(fullest(), u"/, 20% full"_s);
        w.m_diskPage->select(w.m_diskStore.inventory().disks[0].id);
        QTRY_VERIFY(shown().contains(u"20%"_s));
    }

    // The real mount list wakes the window for a change, and only for that.
    void diskMountEvents()
    {
        QFile file(u"/proc/self/mountinfo"_s);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
            QSKIP("No mount list.");
        QSocketNotifier notifier(file.handle(), QSocketNotifier::Exception);
        int woken = 0;
        connect(&notifier, &QSocketNotifier::activated, this, [&] { ++woken; });
        QTest::qWait(500);
        QVERIFY2(woken <= 3, qPrintable(QString::number(woken))); // Not in a loop.
    }

    // A failed disk asks for a scan, and so do ten seconds without one.
    void diskScans()
    {
        using Page = Window::Page;
        DiskFixture f;
        f.disk(u"sda"_s);
        std::atomic<int> scans = 0;
        Window w(f.paths);
        w.m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w.m_makeDiskScanner = [&](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.model = [&scans](const QString &) { ++scans; return u"Disk"_s; };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        w.m_timer->disconnect(&w);
        w.show();
        QTRY_VERIFY(w.devicesReady() && !w.m_refreshActive);
        w.selectPage(Page::Disk);
        QTRY_VERIFY(w.m_diskStore.listed() && !w.m_refreshActive);
        settleSamples(w);
        QTest::qWait(60);
        // One when recording started and one for the visit.
        QCOMPARE(scans.exchange(1), 2);
        const auto tick = [&] {
            w.refresh();
            QTRY_VERIFY(!w.m_refreshActive);
            QTest::qWait(60);
        };
        tick();
        QCOMPARE(scans.load(), 1);
        w.m_diskLastScan -= 10000;
        tick();
        QCOMPARE(scans.load(), 2);
        tick();
        QCOMPARE(scans.load(), 2);
        f.write(u"sys/block/sda/stat"_s, "bad\n");
        tick();
        QCOMPARE(scans.load(), 3);
    }

    // A disk that never answers holds up neither the page nor closing.
    void diskHangs()
    {
        using Page = Window::Page;
        DiskFixture f;
        f.disk(u"sda"_s);
        f.disk(u"sdb"_s);
        struct Gate {
            std::mutex mutex;
            std::condition_variable wake;
            bool open = false;
            std::atomic<int> waiting = 0;
        };
        const auto gate = std::make_shared<Gate>();
        auto w = std::make_unique<Window>(f.paths);
        w->m_makeDiskWatcher = [] { return std::unique_ptr<About::DiskWatcher>{}; };
        w->m_makeDiskScanner = [&f, gate](About::DiskScanner::Publish publish) {
            About::DiskSources sources;
            sources.queue = [gate](const QByteArray &, const char *) {
                std::unique_lock lock(gate->mutex);
                ++gate->waiting;
                gate->wake.wait(lock, [&] { return gate->open; });
                return std::optional<QByteArray>("1");
            };
            return std::make_unique<About::DiskScanner>(publish, f.paths, sources);
        };
        const auto release = qScopeGuard([gate] {
            const std::scoped_lock lock(gate->mutex);
            gate->open = true;
            gate->wake.notify_all();
        });
        w->show();
        QTRY_VERIFY(w->devicesReady() && !w->m_refreshActive);
        w->setPageInterval(Page::Disk, Window::PageInterval::HalfSecond);
        w->selectPage(Page::Disk);
        QTRY_COMPARE(gate->waiting.load(), 1);
        QTRY_COMPARE(w->m_diskStore.inventory().disks.size(), 2); // Listed all the same.
        const auto id = w->m_diskStore.inventory().disks[0].id;
        QTRY_VERIFY(w->m_diskStore.series(id)->counters);
        f.work(u"sda"_s, 5000);
        QTRY_VERIFY(w->m_diskStore.series(id)->rates); // And moving counters count.
        w->selectPage(Page::Memory);
        QTRY_VERIFY(!w->m_refreshActive && w->m_memoryPage->isVisible());
        w->selectPage(Page::Disk);
        QElapsedTimer timer;
        timer.start();
        w.reset();
        QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
        QCOMPARE(gate->waiting.load(), 1);
    }

    void pauseTiming_data()
    {
        QTest::addColumn<int>("index");
        for (int i = 2; i <= 6; ++i)
            QTest::newRow(QByteArray::number(i).constData()) << i;
    }

    void pauseTiming()
    {
        QFETCH(int, index);
        using namespace std::chrono;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        const auto page = Page(index);
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        const auto base = u"sys/bus/pci/devices/0000:01:00.0/"_s;
        f.write(base + u"power/runtime_status"_s, "active");
        f.write(base + u"power/control"_s, "on");
        f.write(base + u"gpu_busy_percent"_s, "30");
        f.write(base + u"drm/card0/dev"_s, "1:3");
        QVERIFY(QFile::link(u"amdgpu"_s, f.paths.path(base + u"driver"_s)));
        auto now = 10000ms;
        int busy = 100, idle = 100;
        auto advance = [&](int ms, int usage) {
            now += milliseconds(ms);
            busy += usage;
            idle += 100 - usage;
            const auto fields = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + "\n";
            f.write(u"proc/stat"_s, "cpu " + fields + "cpu0 " + fields);
        };
        advance(0, 10);
        Window w(f.paths);
        w.m_machine = About::readMachineInfo(f.paths);
        About::GpuInfo card;
        card.driver = u"amdgpu"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        w.m_machine->gpus = {card};
        auto clock = [&] { return About::CpuSampleTime{now, now}; };
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
        w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
        w.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        w.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        w.m_timer->disconnect(&w);
        w.selectPage(Page::Gpu);
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        if (page != Page::Gpu)
            w.setPageInterval(Page::Gpu, Interval::HalfSecond);
        w.selectPage(page);
        settleSamples(w);
        const auto &gpu = w.m_gpuPage->history(0);
        auto tick = [&](int cadence, int jitter, bool recordingGpu) {
            advance(cadence + jitter, 30);
            w.refresh();
            settleSamples(w);
            QCOMPARE(w.m_cpuHistory.last().timeMs, now.count());
            QCOMPARE(w.m_memoryHistory.last().timeMs, now.count());
            QCOMPARE(w.m_cpuHistory.last().cadenceMs, cadence);
            QCOMPARE(w.m_memoryHistory.last().cadenceMs, cadence);
            QCOMPARE(w.m_cpuHistory.last().p, 30.);
            QVERIFY(!w.m_cpuHistory.last().breakBefore && !w.m_memoryHistory.last().breakBefore);
            if (recordingGpu) {
                QCOMPARE(gpu.last().timeMs, now.count());
                QVERIFY(!gpu.last().breakBefore);
            }
        };
        constexpr std::array rates{500, 1000, 2000, 5000};
        for (int from : rates) {
            for (int to : rates) {
                for (bool late : {false, true}) {
                    for (int jitter : {-50, 200}) {
                        w.setPageInterval(page, Interval(from));
                        settleSamples(w);
                        tick(from, 0, true);
                        const auto last = now.count();
                        advance(late ? from - 1 : 1, 90);
                        w.setPageInterval(page, Interval::Paused);
                        settleSamples(w);
                        QCOMPARE(w.m_cpuHistory.last().timeMs, last);
                        QCOMPARE(w.m_memoryHistory.last().timeMs, last);
                        QCOMPARE(gpu.last().timeMs, page == Page::Gpu || !late ? last : now.count());
                        QVERIFY(!gpu.last().breakBefore);
                        tick(2000, jitter, page != Page::Gpu);
                        const auto paused = now.count();
                        advance(late ? 1999 : 1, 80);
                        w.setPageInterval(page, Interval(to));
                        settleSamples(w);
                        QCOMPARE(w.m_cpuHistory.last().timeMs, paused);
                        QCOMPARE(w.m_memoryHistory.last().timeMs, paused);
                        QCOMPARE(gpu.last().timeMs, page == Page::Gpu || late ? now.count() : paused);
                        QCOMPARE(gpu.last().breakBefore, page == Page::Gpu);
                        tick(to, jitter, true);
                    }
                }
            }
        }
        // A 1 ms pause is below every missed-tick threshold.
        advance(1, 10);
        w.setPageInterval(page, Interval::Paused);
        settleSamples(w);
        advance(1, 10);
        w.setPageInterval(page, Interval::TwoSeconds);
        settleSamples(w);
        QCOMPARE(gpu.last().breakBefore, page == Page::Gpu);
        tick(2000, 0, true);
    }

    void pauseStartup()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        for (Page page : {Page::Network, Page::Cpu, Page::Memory, Page::Gpu}) {
            Fixture f;
            f.write(u"proc/stat"_s, "cpu 10 0 0 10\ncpu0 10 0 0 10\n");
            f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
            Window w(f.paths);
            w.m_timer->disconnect(&w);
            w.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
            w.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
            w.selectPage(page);
            w.setPageInterval(page, Interval::Paused);
            QVERIFY(!w.recording() && !w.m_timer->isActive());
            QVERIFY(!w.m_cpuPage || !w.m_cpuPage->m_frozenHistory);
            QVERIFY(!w.m_memoryPage || !w.m_memoryPage->m_frozenHistory);
            w.m_networkResyncPending = w.m_gpuPending = true;
            QFuture<Window::Refresh> primary;
            connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [&] {
                if (!w.m_networkHistoryActive)
                    primary = w.m_watcher.future();
            });
            w.show();
            QTRY_VERIFY(w.m_background && !w.m_refreshActive);
            const auto seed = primary.result();
            QCOMPARE(seed.task.kind, Window::SampleKind::Seed);
            QVERIFY(seed.task.background && seed.seeded && w.m_machine && w.m_machineUiPending);
            QVERIFY(!seed.graphPoint && seed.memoryGraph);
            QVERIFY(w.m_cpuHistory.isEmpty() && w.m_memoryHistory.isEmpty());
            f.write(u"proc/stat"_s, "cpu 20 0 0 20\ncpu0 20 0 0 20\n");
            w.refresh();
            settleSamples(w);
            QCOMPARE(w.m_cpuHistory.size(), 1);
            QCOMPARE(w.m_cpuHistory.last().p, 50.);
            QCOMPARE(w.m_memoryHistory.size(), 1);
            QCOMPARE(bool(w.m_networkCapture), page != Page::Network);
            QVERIFY(!w.m_networkWatcher && !w.m_networkNotifier);
            QVERIFY(!w.m_memoryCollector && !w.m_gpuCollector && !w.m_processReader);
            QCOMPARE(w.m_networkResyncPending, page == Page::Network);
            QVERIFY(w.m_gpuPending);
            if (w.m_cpuPage)
                QVERIFY(w.m_cpuPage->m_frozenHistory && w.m_cpuPage->m_frozenHistory->isEmpty());
            if (w.m_memoryPage)
                QVERIFY(w.m_memoryPage->m_frozenHistory && w.m_memoryPage->m_frozenHistory->isEmpty());

            // Withhold delivery until after resume. This late point must not
            // get through even on the same page with the same timer interval.
            w.refresh();
            w.m_watcher.waitForFinished();
            const auto late = w.m_watcher.result();
            QVERIFY(late.graphPoint && late.task.background);
            w.setPageInterval(page, Interval::TwoSeconds);
            QVERIFY(late.task.stop.stop_requested());
            settleSamples(w);
            QVERIFY(!w.m_machineUiPending);
            QCOMPARE(w.m_cpuHistory.size(), 1);
            QCOMPARE(w.m_memoryHistory.size(), 1);
            QVERIFY(w.m_watcher.result().task.resetPower);
            if (page == Page::Memory)
                QVERIFY(w.m_watcher.result().task.reopenMemory);
            if (page == Page::Network)
                QVERIFY(w.m_watcher.result().task.resyncNetwork);
            if (page == Page::Gpu)
                QVERIFY(w.m_watcher.result().task.gpuEntry);
        }
    }

    void pauseCopies()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono;
        for (bool cpu : {true, false}) {
            const auto page = cpu ? Page::Cpu : Page::Memory;
            Fixture f;
            auto now = milliseconds(About::cpuHistoryTimeMs()) - 130s;
            int busy = 100, idle = 100;
            auto write = [&](int usage) {
                busy += usage;
                idle += 100 - usage;
                const auto fields = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + "\n";
                f.write(u"proc/stat"_s, "cpu " + fields + "cpu0 " + fields);
                f.write(u"proc/meminfo"_s, "MemTotal: 1000000 kB\nMemAvailable: "
                        + QByteArray::number((100 - usage) * 10000) + " kB\n");
            };
            write(10);
            Window w(f.paths);
            stopWhenHidden(w);
            w.m_timer->disconnect(&w);
            w.m_machine = About::readMachineInfo(f.paths);
            w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine,
                [&] { return About::CpuSampleTime{now, now}; });
            w.selectPage(page);
            w.show();
            QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
            auto tick = [&](int usage) {
                now += 2s;
                write(usage);
                w.refresh();
                settleSamples(w);
            };
            tick(90);
            tick(20);
            auto *graph = w.findChild<QWidget *>(cpu ? u"cpuGraph"_s : u"memoryGraph"_s);
            QVERIFY(graph);
            auto hover = [&] {
                const QPoint pos(qRound((graph->width() - 1) * (118. / 120)), graph->height() / 2);
                QHelpEvent help(QEvent::ToolTip, pos, graph->mapToGlobal(pos));
                QApplication::sendEvent(graph, &help);
                return QToolTip::isVisible() ? QToolTip::text() : QString();
            };
            auto copySize = [&] {
                if (cpu)
                    return w.m_cpuPage->m_frozenHistory ? w.m_cpuPage->m_frozenHistory->size() : -1;
                return w.m_memoryPage->m_frozenHistory ? w.m_memoryPage->m_frozenHistory->size() : -1;
            };
            const auto initial = graph->grab().toImage();
            const auto description = graph->accessibleDescription();
            const auto tip = hover();
            QVERIFY(!tip.isEmpty());
            w.setPageInterval(page, Interval::Paused);
            settleSamples(w);
            QCOMPARE(copySize(), 2);
            for (int i = 0; i < 63; ++i)
                tick(30);
            QCOMPARE(w.m_cpuHistory.size(), 60);
            QCOMPARE(w.m_memoryHistory.size(), 60);
            QCOMPARE(copySize(), 2);
            QCOMPARE(graph->grab().toImage(), initial);
            const auto timer = w.m_timer->id();
            QSignalSpy finished(&w.m_watcher, &QFutureWatcherBase::finished);
            w.resize(w.width() + 120, w.height() + 80);
            auto palette = w.palette();
            palette.setColor(QPalette::Highlight, Qt::green);
            w.setPalette(palette);
            auto font = w.font();
            font.setPixelSize(16);
            w.setFont(font);
            QEvent language(QEvent::LanguageChange);
            QApplication::sendEvent(w.m_pages->currentWidget(), &language);
            if (cpu) {
                const auto buttons = w.m_cpuPage->findChildren<QPushButton *>();
                buttons.at(1)->click();
                buttons.at(0)->click();
            }
            QCoreApplication::processEvents();
            QCOMPARE(graph->accessibleDescription(), description);
            QCOMPARE(hover(), tip);
            QCOMPARE(finished.size(), 0);
            QCOMPARE(w.m_timer->id(), timer);
            w.setPageInterval(page, Interval::TwoSeconds);
            QCOMPARE(copySize(), -1);
            settleSamples(w);
            QVERIFY(graph->accessibleDescription() != description);
            QVERIFY(hover() != tip);
            tick(40);
            QVERIFY(w.m_cpuHistory.last().p && !w.m_cpuHistory.last().breakBefore);
            QVERIFY(!w.m_memoryHistory.last().breakBefore);
            w.setPageInterval(page, Interval::Paused);
            settleSamples(w);
            QCOMPARE(copySize(), 60);
            tick(60);
            w.selectPage(cpu ? Page::Memory : Page::Cpu);
            QCOMPARE(copySize(), -1);
            settleSamples(w);
            tick(80);
            w.selectPage(page);
            settleSamples(w);
            QCOMPARE(copySize(), 60);
            if (cpu)
                QCOMPARE(w.m_cpuPage->m_frozenHistory->last().p, 80.);
            else
                QCOMPARE(w.m_memoryPage->m_frozenHistory->last().inUseKib, 800000);
            w.hide();
            QVERIFY(!w.recording() && !w.m_timer->isActive());
            QCOMPARE(copySize(), 60);
            w.setPageInterval(page, Interval::OneSecond);
            QCOMPARE(copySize(), -1);
        }
    }

    void pauseMatrix_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("mask");
        for (int mode : {0, 1, 2}) {
            for (int mask = 1; mask < 16; ++mask) {
                const auto name = QByteArray(mode == 0 ? "amd" : mode == 1 ? "whole" : "apps")
                    + '-' + QByteArray::number(mask, 2).rightJustified(4, '0');
                QTest::newRow(name.constData()) << mode << mask;
            }
        }
    }

    void pauseMatrix()
    {
        QFETCH(int, mode);
        QFETCH(int, mask);
        using namespace std::chrono_literals;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        namespace N = NetworkTestFixture;
        N::Fixture f;
        f.device(u"eth2"_s, 2);
        f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.file(u"proc/loadavg"_s, "1.00 2.00 3.00 1/2 3\n");
        f.file(u"proc/pressure/memory"_s, "some avg10=1.50 avg60=1.00 avg300=0.50 total=0\n");
        f.file(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0");
        f.file(u"sys/class/powercap/intel-rapl:0/energy_uj"_s, "1000000");
        const auto base = u"sys/bus/pci/devices/0000:01:00.0/"_s;
        f.file(base + u"drm/card0/dev"_s, "1:3");
        f.file(base + u"power/runtime_status"_s, mode ? "suspended" : "active");
        f.file(base + u"power/control"_s, "on");
        f.file(base + u"gpu_busy_percent"_s, "32");
        f.file(base + u"vcn_busy_percent"_s, "10");
        f.file(base + u"mem_info_vram_used"_s, "512");
        f.file(base + u"mem_info_vram_total"_s, "1024");
        About::GpuInfo card;
        card.driver = mode ? u"i915"_s : u"amdgpu"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        QVERIFY(QFile::link(card.driver, f.paths.path(base + u"driver"_s)));
        if (mode) {
            QVERIFY(QDir().mkpath(f.paths.path(u"usr/lib"_s)));
            QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                                f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
        }
        const auto advance = [&] {
            f.now += 2s;
            f.rx += 2000;
            const auto n = QByteArray::number(f.now.count() / 1000000);
            const auto fields = n + " 0 0 " + n + "\n";
            f.file(u"proc/stat"_s, "cpu " + fields + "cpu0 " + fields);
        };
        advance();
        int opened = 0, closed = 0, drained = 0;
        Window w(f.paths);
        w.m_makeNetworkWatcher = [&] {
            return std::make_unique<About::NetworkWatcher>(
                std::make_unique<NetworkEventTransport>(opened, closed, drained));
        };
        useNetworkFixture(w, f);
        auto clock = [&] { return About::CpuSampleTime{f.now, f.now}; };
        w.m_machine = About::readMachineInfo(f.paths);
        w.m_machine->gpus = {card};
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
        w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
        w.m_timer->disconnect(&w);
        w.selectPage(Page::Gpu);
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        if (mode == 2) {
            w.chooseIntel(w.m_gpuStore.selected(), About::IntelSource::Apps);
            settleSamples(w);
        }
        if (mode)
            QCOMPARE(w.m_gpuPage->choice().source, mode == 1 ? About::IntelSource::Whole : About::IntelSource::Apps);
        constexpr std::array pages{Page::Cpu, Page::Memory, Page::Network, Page::Gpu};
        for (int i = 0; i < 4; ++i) {
            if (mask & (1 << i))
                w.setPageInterval(pages[i], Interval::Paused);
        }
        settleSamples(w);
        struct Paints : QObject {
            int count = 0;
            bool eventFilter(QObject *, QEvent *e) override
            {
                count += e->type() == QEvent::Paint || e->type() == QEvent::UpdateRequest;
                return false;
            }
        } paints;
        w.installEventFilter(&paints);
        const auto &gpu = w.m_gpuPage->history(0);
        for (int i = 0; i < 4; ++i) {
            const bool paused = mask & (1 << i);
            const bool network = !(mask & 4);
            const bool record = !(mask & 8) && (pages[i] == Page::Gpu || mode != 2);
            w.selectPage(pages[i]);
            settleSamples(w);
            for (int flush = 0; flush < 4; ++flush)
                QCoreApplication::processEvents();
            QCOMPARE(w.m_background, paused);
            QCOMPARE(w.m_samplingCadence.has_value(), !paused);
            QVERIFY(w.m_timer->isActive());
            QCOMPARE(w.m_timer->interval(), 2000);
            QCOMPARE(bool(w.m_networkWatcher), network);
            QCOMPARE(bool(w.m_networkNotifier), network);
            QCOMPARE(opened - closed, int(network));
            auto labels = [&] {
                QStringList values;
                for (auto *label : w.m_pages->currentWidget()->findChildren<QLabel *>())
                    values << label->text() << label->toolTip();
                return values;
            };
            const auto frozen = labels();
            const int cpu = w.m_cpuHistory.size(), memory = w.m_memoryHistory.size(), points = gpu.size();
            const int requests = f.routeSocket->sent.size();
            paints.count = 0;
            PauseTrace trace{f.dir.path() + u'/', {}};
            pauseTrace = &trace;
            const auto reset = qScopeGuard([] { pauseTrace = nullptr; });
            for (int tick = 1; tick <= 5; ++tick) {
                advance();
                trace.files.clear();
                w.refresh();
                settleSamples(w);
                QCoreApplication::processEvents();
                const auto ms = f.now.count() / 1000000;
                QCOMPARE(w.m_cpuHistory.size(), cpu + tick);
                QCOMPARE(w.m_memoryHistory.size(), memory + tick);
                QCOMPARE(w.m_cpuHistory.last().timeMs, ms);
                QCOMPARE(w.m_memoryHistory.last().timeMs, ms);
                QCOMPARE(w.m_cpuHistory.last().p, 50.);
                QCOMPARE(w.m_memoryHistory.last().inUseKib, 600);
                QVERIFY(!w.m_cpuHistory.last().breakBefore && !w.m_memoryHistory.last().breakBefore);
                QCOMPARE(gpu.size(), points + (record ? tick : 0));
                if (record) {
                    QCOMPARE(gpu.last().timeMs, ms);
                    QCOMPARE(gpu.last().values[0], mode ? 0u : 32u);
                    QVERIFY(!gpu.last().breakBefore);
                }
                QCOMPARE(f.routeSocket->sent.size(), requests + (network ? tick : 0));
                if (!paused)
                    continue;
                QStringList expected{u"proc/stat"_s, u"proc/meminfo"_s};
                if (record) {
                    expected << base + u"power/runtime_status"_s;
                    if (!mode)
                        expected << base + u"power/control"_s << base + u"mem_info_vram_used"_s
                                 << base + u"gpu_busy_percent"_s << base + u"vcn_busy_percent"_s;
                }
                if (network)
                    expected << u"sys/class/net/eth2/flags"_s << u"sys/devices/pci/2/power/runtime_status"_s;
                QCOMPARE(trace.files, expected);
                QCOMPARE(labels(), frozen);
                QCOMPARE(paints.count, 0);
            }
        }
    }

    void gpuHistoryTiming()
    {
        using namespace std::chrono;
        using Interval = Window::PageInterval;
        Fixture f;
        Window w(f.paths);
        w.m_background = true;
        qint64 start = 10000;
        auto due = [&](qint64 now) {
            return Window::due(now, start, int(w.m_gpuInterval), true, w.recordingCadence().count());
        };
        w.m_gpuInterval = Interval::FiveSeconds;
        QVERIFY(!due(14249));
        QVERIFY(due(14250));
        w.m_gpuInterval = Interval::TwoSeconds;
        QVERIFY(due(10001));
        w.m_background = false;
        for (int shown : {500, 1000, 2000, 5000}) {
            for (int gpu : {500, 1000, 2000, 5000}) {
                w.m_samplingCadence = milliseconds(shown);
                w.m_gpuInterval = Interval(gpu);
                // Late reading followed by an early regular tick. Even 250 ms
                // at equal 500 ms cadences must count.
                for (int jitter : {-50, 0, 200}) {
                    About::GpuStore store;
                    About::GpuPage page(store);
                    About::GpuInfo card;
                    card.driver = u"amdgpu"_s;
                    page.setCards({card});
                    About::GpuSnapshot s;
                    s.index = 0;
                    s.state = About::GpuState::Active;
                    s.usagePercent = {About::GpuValueState::Fresh, 20, {}, {}};
                    qint64 last = start = 10200;
                    QList<qint64> times;
                    for (int i = 1; i <= 25; ++i) {
                        const auto now = 10000 + i * shown + jitter;
                        const bool expected = shown >= gpu || 100 * (now - last) >= 85 * gpu;
                        QCOMPARE(due(now), expected);
                        if (expected) {
                            // At 5 s, tick 25 evicts tick 1 exactly at the open left edge.
                            while (!times.isEmpty() && now - times.front() >= 120000)
                                times.removeFirst();
                            times << now;
                            last = now;
                        }
                        if (due(now)) {
                            s.time.boottime = milliseconds(now);
                            page.apply(s, std::max(shown, gpu), true);
                            start = now;
                        }
                    }
                    const auto &points = page.history(0);
                    QCOMPARE(points.size(), times.size());
                    for (int i = 0; i < points.size(); ++i) {
                        QCOMPARE(points[i].timeMs, times[i]);
                        QCOMPARE(points[i].cadenceMs, std::max(shown, gpu));
                    }
                }
            }
        }
    }

    void gpuHistoryPages()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono;
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        const auto base = u"sys/bus/pci/devices/0000:01:00.0/"_s;
        const auto status = base + u"power/runtime_status"_s;
        const auto display = base + u"drm/card0/card0-DP-1/status"_s;
        f.write(status, "active");
        f.write(display, "connected");
        f.write(base + u"power/control"_s, "auto");
        f.write(base + u"gpu_busy_percent"_s, "32");
        QVERIFY(QFile::link(u"amdgpu"_s, f.paths.path(base + u"driver"_s)));
        auto now = 10000ms, sleep = 0ms;
        auto clock = [&] { return About::CpuSampleTime{now, now + sleep}; };
        Window w(f.paths);
        stopWhenHidden(w);
        w.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        w.m_machine = About::readMachineInfo(f.paths);
        About::GpuInfo card;
        card.driver = u"amdgpu"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        w.m_machine->gpus = {card};
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
        w.m_timer->disconnect(&w);
        w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        QVERIFY(w.m_gpuCollector && !w.m_gpuPage);
        w.selectPage(Page::Gpu);
        QTRY_VERIFY(!w.m_refreshActive);
        now += 2s;
        w.refresh();
        QTRY_VERIFY(!w.m_refreshActive);
        const auto &h = w.m_gpuPage->history(0);
        auto visit = [&](Page page) {
            now += 2s;
            const auto n = h.size();
            w.selectPage(page);
            QTRY_VERIFY(!w.m_refreshActive);
            QCOMPARE(h.size(), n + 1);
            QCOMPARE(h.last().timeMs, (now + sleep).count());
            QVERIFY(!h.last().breakBefore);
            QCOMPARE(h.last().values[0].value_or(0), 32);
            if (page != Page::Gpu) {
                const auto result = w.m_watcher.result();
                QCOMPARE(result.task.kind, Window::SampleKind::GpuHistory);
                QVERIFY(!result.cpu && !result.memoryGraph && !result.graphPoint);
            }
        };
        for (Page page : {Page::Applications, Page::Processes, Page::Network, Page::Memory, Page::Cpu}) {
            visit(page);
            visit(Page::Gpu);
        }
        visit(Page::Cpu);
        for (auto interval : {Interval::FiveSeconds, Interval::TwoSeconds}) {
            now += 2s;
            w.setPageInterval(Page::Cpu, interval);
            QTRY_VERIFY(!w.m_refreshActive);
            QCOMPARE(h.last().cadenceMs, int(interval));
            QCOMPARE(h.last().timeMs, now.count());
        }
        for (int gap = 0; gap < 7; ++gap) {
            const int n = h.size();
            now += 2s;
            switch (gap) {
            case 0: w.hide(); break;
            case 1: w.showMinimized(); break;
            case 2: w.setPageInterval(Page::Cpu, Interval::Paused); break;
            case 3: w.setPageInterval(Page::Gpu, Interval::Paused); break;
            case 4: f.write(display, "disconnected"); break;
            case 5: f.write(status, "suspended"); break;
            case 6: sleep += 1s; break;
            }
            if (gap < 2)
                QTRY_VERIFY(!w.m_samplingCadence);
            if (gap == 2) {
                QTRY_VERIFY(!w.m_refreshActive);
                QCOMPARE(h.size(), n + 1); // CPU pause seed still records the GPU.
                QVERIFY(!h.last().breakBefore);
                now += 2s;
            }
            if (gap != 6) {
                w.refresh();
                QTRY_VERIFY(!w.m_refreshActive);
                QCOMPARE(h.size(), n + (gap == 2 ? 2 : 0));
            }
            now += 2s;
            if (gap < 2)
                w.showNormal();
            else if (gap == 2)
                w.setPageInterval(Page::Cpu, Interval::TwoSeconds);
            else {
                w.setPageInterval(Page::Gpu, Interval::TwoSeconds);
                f.write(display, "connected");
                f.write(status, "active");
                w.refresh();
            }
            QTRY_VERIFY(!w.m_refreshActive);
            QCOMPARE(h.size(), n + (gap == 2 ? 3 : 1));
            QCOMPARE(h.last().breakBefore, gap != 2);
            now += 2s;
            w.refresh();
            QTRY_VERIFY(!w.m_refreshActive);
            QVERIFY(!h.last().breakBefore);
        }
        visit(Page::Gpu);

        // The timer must follow visibility even though the foreground
        // cadence is empty on both sides of every change (#274).
        w.setCpuInterval(Interval::Paused);
        w.selectPage(Page::Cpu);
        settleSamples(w);
        auto *copy = w.m_cpuPage->m_frozenHistory.get();
        QVERIFY(copy);
        int ticks = 200;
        auto sharedTick = [&] {
            now += 2s;
            const auto n = QByteArray::number(++ticks);
            const auto fields = n + " 0 0 " + n + "\n";
            f.write(u"proc/stat"_s, "cpu " + fields + "cpu0 " + fields);
            w.refresh();
            settleSamples(w);
        };
        sharedTick();
        for (bool minimize : {false, true}) {
            const auto last = h.last().timeMs;
            if (minimize)
                w.showMinimized();
            else
                w.hide();
            QCoreApplication::processEvents();
            QVERIFY(!w.m_timer->isActive() && !w.recording());
            QVERIFY(w.m_resetUsageOnNextSample && w.m_usageBreakPending && w.m_memoryResumeBreak);
            w.refresh();
            QVERIFY(!w.m_refreshActive);
            QCOMPARE(w.m_cpuPage->m_frozenHistory.get(), copy);
            now += 1ms;
            w.showNormal();
            QTRY_VERIFY(w.m_background && !w.m_refreshActive);
            QVERIFY(w.m_timer->isActive() && !w.m_samplingCadence);
            QCOMPARE(w.m_cpuPage->m_frozenHistory.get(), copy);
            QVERIFY(!w.m_resetUsageOnNextSample);
            QCOMPARE(h.last().timeMs, last + 1);
            QVERIFY(h.last().breakBefore);
            sharedTick();
            QVERIFY(w.m_cpuHistory.last().p && w.m_cpuHistory.last().breakBefore);
            QVERIFY(w.m_memoryHistory.last().breakBefore && !h.last().breakBefore);
            sharedTick();
            QVERIFY(!w.m_cpuHistory.last().breakBefore && !w.m_memoryHistory.last().breakBefore);
        }
        sleep += 1s;
        sharedTick();
        QVERIFY(!w.m_cpuHistory.last().p && w.m_memoryHistory.last().breakBefore && h.last().breakBefore);
        sharedTick();
        QVERIFY(w.m_cpuHistory.last().p && w.m_cpuHistory.last().breakBefore);
        QVERIFY(!w.m_memoryHistory.last().breakBefore && !h.last().breakBefore);
    }

    void hoverBetweenReadings()
    {
        const auto check = []<typename Point>() {
            Point points[2]{};
            points[0].timeMs = 1000;
            points[1].timeMs = 4800;
            points[0].cadenceMs = points[1].cadenceMs = 2000;
            const auto nearest = [&](qint64 time) {
                return About::nearestHistoryPoint<Point>(2, [&](int i) -> const Point & { return points[i]; },
                    [](const Point &) { return true; }, 4800, time, 120000);
            };
            QCOMPARE(nearest(2800), &points[0]);
            QCOMPARE(nearest(3000), &points[1]);
            points[1].breakBefore = true;
            QVERIFY(!nearest(2800) && !nearest(3000));
        };
        check.operator()<About::CpuPoint>();
        check.operator()<About::MemoryPoint>();
        check.operator()<About::NetworkPoint>();
    }

    void restoreIntel_data()
    {
        QTest::addColumn<bool>("installed");
        QTest::newRow("missing") << false;
        QTest::newRow("failed") << true;
    }

    void restoreIntel()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        QFETCH(bool, installed);
        qputenv("PTM_TEST_HELPER", "fast");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        About::GpuInfo card;
        card.driver = u"i915"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        const auto base = u"sys/bus/pci/devices/"_s + card.pciAddress + u'/';
        f.write(base + u"power/runtime_status"_s, "active");
        f.write(base + u"drm/card0/dev"_s, "1:3");
        QVERIFY(QFile::link(card.driver, f.paths.path(base + u"driver"_s)));
        if (installed) {
            QVERIFY(QDir().mkpath(f.paths.path(u"usr/lib"_s)));
            QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                                f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
        }
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        w.m_clockSettings->loaded = {};
        w.setPageInterval(Page::Network, Interval::Paused);
        w.m_machine = About::readMachineInfo(f.paths);
        w.m_machine->gpus = {card};
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine);
        if (installed)
            w.applySettings({false, Interval::TwoSeconds});
        w.selectPage(Page::Gpu);
        w.show();
        QTRY_VERIFY(w.m_firstResult && w.m_samplingCadence && !w.m_refreshActive);
        auto *page = w.m_gpuPage;
        auto *plot = page->findChild<QWidget *>(u"gpuPlot0"_s);
        auto *caption = page->findChild<QLabel *>(u"gpuUsageCaption"_s);
        auto *shared = page->findChild<QLabel *>(u"gpuSharedCaption"_s);
        QCOMPARE(plot->accessibleName(), u"Usage"_s);
        if (installed)
            QTRY_VERIFY(w.m_gpuSessions[0].helper && w.m_gpuSessions[0].helper->totals().received);
        w.hide();
        QTRY_VERIFY(!w.m_visibleSampling);
        if (installed) {
            auto *child = w.m_gpuSessions[0].helper->findChild<QProcess *>();
            QVERIFY(child && child->state() == QProcess::Running);
            child->terminate(); // Our own fake helper.
            QTRY_VERIFY(page->choice().failed);
        } else {
            w.applySettings({false, Interval::TwoSeconds}); // First device discovery while hidden.
            QTRY_VERIFY(page->choice().missing);
        }
        settleSamples(w);
        QCOMPARE(page->choice().source, About::IntelSource::Apps);
        QCOMPARE(plot->accessibleName(), u"Usage"_s);
        QString beforeSeed;
        connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [&] {
            beforeSeed = plot->accessibleName();
        }, Qt::SingleShotConnection);
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        QCOMPARE(beforeSeed, u"App usage"_s);
        QCOMPARE(plot->accessibleName(), beforeSeed);
        const auto reason = installed ? u"stopped working"_s : u"isn't installed"_s;
        QVERIFY(caption->toolTip().contains(reason));
        QVERIFY(page->findChild<QLabel *>(u"gpuUsage"_s)->toolTip().contains(reason));
        QVERIFY(!shared->toolTip().contains(u"10 seconds"));
    }

    void restoreNetwork_data()
    {
        QTest::addColumn<bool>("expired");
        QTest::addColumn<bool>("suspended");
        QTest::addColumn<bool>("pauseBreak");
        QTest::addColumn<bool>("paused");
        QTest::newRow("fresh") << false << false << false << false;
        QTest::newRow("expired") << true << false << false << false;
        QTest::newRow("suspended") << false << true << false << false;
        QTest::newRow("break") << false << false << true << false;
        QTest::newRow("paused") << true << true << true << true;
    }

    void restoreNetwork()
    {
        using namespace std::chrono_literals;
        using Page = Window::Page;
        QFETCH(bool, expired);
        QFETCH(bool, suspended);
        QFETCH(bool, pauseBreak);
        QFETCH(bool, paused);
        NetworkTestFixture::Fixture f;
        f.device(u"eth2"_s, 2);
        f.now = std::chrono::milliseconds(About::cpuHistoryTimeMs()) - (expired ? 12s : 2s);
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        useNetworkFixture(w, f);
        w.m_clockSettings->loaded = {};
        w.applySettings({false, Window::PageInterval::TwoSeconds});
        w.selectPage(Page::Network);
        w.show();
        QTRY_VERIFY(w.m_firstResult && w.m_samplingCadence && !w.m_refreshActive);
        f.now += 2s;
        f.rx += 2000;
        w.refresh();
        settleSamples(w);
        auto *rate = w.m_networkPage->findChild<QLabel *>(u"networkReceive"_s);
        const auto previous = rate->text();
        QVERIFY(previous != u"—"_s);
        if (paused) {
            w.setPageInterval(Page::Network, Window::PageInterval::Paused);
            settleSamples(w);
        }
        w.hide();
        QTRY_VERIFY(!w.m_visibleSampling);
        QVERIFY(w.m_networkSampleTime);
        if (suspended)
            w.m_networkSampleTime->monotonic += 2s;
        w.m_networkPauseBreak = pauseBreak;
        QString beforeSeed;
        connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [&] {
            beforeSeed = rate->text();
        }, Qt::SingleShotConnection);
        w.show();
        QTRY_VERIFY(w.m_visibleSampling && !w.m_refreshActive);
        if (paused)
            QCOMPARE(rate->text(), previous);
        else
            QCOMPARE(beforeSeed, (expired || suspended || pauseBreak) ? u"—"_s : previous);
    }

    void hiddenStartup()
    {
        using namespace std::chrono_literals;
        using Interval = Window::PageInterval;
        using Page = Window::Page;
        NetworkTestFixture::Fixture f;
        f.device(u"eth2"_s, 2);
        f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.file(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        int opens = 0, closes = 0, drains = 0;
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        w.m_clockSettings->loaded = {};
        useNetworkFixture(w, f);
        w.m_makeNetworkWatcher = [&] {
            return std::make_unique<About::NetworkWatcher>(
                std::make_unique<NetworkEventTransport>(opens, closes, drains));
        };
        w.showMinimized();
        QTRY_VERIFY(w.isMinimized() && !w.m_visibleSampling);
        // The switches aren't known yet, so nothing is read while hidden.
        QVERIFY(!w.recording() && !w.m_refreshActive && !w.m_firstResult && !w.m_timer->isActive());
        QCOMPARE(opens, 0);
        QVERIFY(f.routeSocket->sent.isEmpty());
        QCOMPARE(w.steadyStateCounters().memoryReadRequests, 0u);
        w.applySettings({false, Interval::FiveSeconds});
        QVERIFY(w.m_background && w.m_timer->isActive());
        settleSamples(w);
        QVERIFY(w.m_firstResult);
        QCOMPARE(w.steadyStateCounters().memoryReadRequests, 0u);
        QCOMPARE(opens, 1);
        QVERIFY(w.m_networkStore.series(2) && w.m_networkStore.series(2)->counters);
        QVERIFY(!w.m_networkPage && !w.m_gpuPage);
        QCOMPARE(w.m_timer->interval(), 2000);
        w.showNormal();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive && w.m_appHardwareApplied);
        w.setPageInterval(Page::Network, Interval::Paused);
        w.setPageInterval(Page::Gpu, Interval::Paused);
        w.selectPage(Page::Network);
        settleSamples(w);
        const auto requests = f.routeSocket->sent.size();
        const auto timer = w.m_timer->id();
        w.hide();
        QVERIFY(!w.m_visibleSampling && w.m_background);
        QCOMPARE(w.m_timer->id(), timer);
        QVERIFY(!w.m_refreshActive && !w.m_networkWatcher);
        w.refresh();
        settleSamples(w);
        QVERIFY(w.m_watcher.result().task.background);
        QCOMPARE(requests, f.routeSocket->sent.size());
        QCOMPARE(closes, 1);
        w.close();
        QVERIFY(!w.recording());
    }

    void hiddenActions()
    {
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 67108864 kB\nMemAvailable: 50000000 kB\n");
        f.app(u"editor"_s, 101, "Editor");
        f.pss(101, 262144);
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        auto source = std::make_shared<About::EndTaskSource>();
        source->procRoot = f.paths.path(u"proc"_s);
        w.m_endTaskSource = source;
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        selectCloseRow(w, u"Editor"_s);
        QVERIFY(w.m_endTask->isEnabled());
        w.showMinimized();
        QTRY_VERIFY(!w.m_samplingCadence && w.recording());
        QVERIFY(!w.m_closeApplication->isEnabled() && !w.m_endTask->isEnabled());
        w.showNormal();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        QVERIFY(w.m_closeApplication->isEnabled() && w.m_endTask->isEnabled());
    }

    void hiddenPrecise()
    {
        using namespace About;
        using namespace std::chrono_literals;
        using Page = Window::Page;
        Fixture f;
        f.clockFiles();
        f.hybridCpu();
        f.write(u"run/platinum-task-manager.counters"_s,
                QByteArray::fromStdString(Priv::recordText({std::string(32, 'a'), 2})));
        f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        auto now = 10s;
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        w.m_clockSettings->loaded = {};
        w.applySettings({true, Window::PageInterval::FiveSeconds});
        w.m_machine = readMachineInfo(f.paths);
        auto source = std::make_unique<TestClockEvents>();
        auto *events = source.get();
        w.m_cpuCollector = std::make_unique<CpuCollector>(f.paths, *w.m_machine, [&] {
            return CpuSampleTime{now, now};
        }, CpuCollector::FixtureFiles::Reopen, std::move(source));
        auto release = qScopeGuard([&] { events->resume.release(); });
        w.selectPage(Page::Cpu);
        w.show();
        QTRY_VERIFY(w.m_countersWanted && !w.m_refreshActive);
        const auto generation = w.m_clockGeneration;
        const int count = w.m_cpuHistory.size();
        now += 5s;
        f.write(u"proc/stat"_s, "cpu 6 0 0 24\ncpu0 3 0 0 12\ncpu1 3 0 0 12\nintr 0\n");
        events->gate = true;
        w.refresh();
        QVERIFY(events->entered.tryAcquire(1, 2000));
        w.hide();
        QVERIFY(w.m_clockGeneration != generation && !w.m_countersWanted && w.m_stopCountersPending);
        QVERIFY(!w.m_stop.stop_requested());
        events->resume.release();
        settleSamples(w);
        QCOMPARE(w.m_cpuHistory.size(), count + 1);
        QCOMPARE(w.m_cpuHistory.last().p, 25.);
        QCOMPARE(w.m_cpuHistory.last().e, 25.);
        QCOMPARE(fcntl(events->leader, F_GETFD), -1);
        QVERIFY(!w.m_stopCountersPending && w.recording());
        const auto reads = events->reads;
        now += 5s;
        f.write(u"proc/stat"_s, "cpu 10 0 0 28\ncpu0 5 0 0 14\ncpu1 5 0 0 14\nintr 0\n");
        w.refresh();
        settleSamples(w);
        QCOMPARE(events->reads, reads);
        QVERIFY(!w.m_cpuHistory.last().breakBefore && !w.m_memoryHistory.last().breakBefore);
        w.show();
        QTRY_VERIFY(w.m_countersWanted && !w.m_refreshActive);
        // A page switch queues a replacement seed behind the old reading.
        w.refresh();
        w.selectPage(Page::Memory);
        QVERIFY(w.m_immediateSamplePending);
        w.hide();
        settleSamples(w);
        const auto seed = w.m_watcher.result().task;
        QCOMPARE(seed.kind, Window::SampleKind::Seed);
        QVERIFY(seed.background);
        QVERIFY(!w.m_memoryCollector);
    }

    void hiddenSampling_data()
    {
        using Page = Window::Page;
        QTest::addColumn<int>("pageIndex");
        QTest::addColumn<int>("period");
        QTest::addColumn<int>("method");
        QTest::addColumn<bool>("inFlight");
        for (Page page : {Page::Applications, Page::Processes, Page::Cpu, Page::Memory, Page::Network, Page::Gpu}) {
            for (int ms : {500, 1000, 2000, 5000}) {
                if ((page == Page::Applications || page == Page::Processes) && ms != 2000)
                    continue;
                for (int how : {0, 1, 2}) {
                    const auto name = QByteArray::number(int(page)) + "-" + QByteArray::number(ms)
                        + "-" + QList<QByteArray>{"hidden", "minimized", "unexposed"}[how];
                    QTest::newRow(name) << int(page) << ms << how << false;
                    if (!how)
                        QTest::newRow(name + "-reading") << int(page) << ms << how << true;
                }
            }
        }
    }

    void hiddenSampling()
    {
        using namespace std::chrono_literals;
        using Page = Window::Page;
        using Kind = Window::SampleKind;
        using Interval = Window::PageInterval;
        QFETCH(int, pageIndex);
        QFETCH(int, period);
        QFETCH(int, method);
        QFETCH(bool, inFlight);
        const auto page = Page(pageIndex);
        NetworkTestFixture::Fixture f;
        f.device(u"eth2"_s, 2);
        f.now = std::chrono::milliseconds(About::cpuHistoryTimeMs());
        const auto advance = [&](int ms) {
            f.now += std::chrono::milliseconds(ms);
            f.rx += ms;
            const auto n = QByteArray::number(f.now.count() / 1000000);
            const auto fields = n + " 0 0 " + n + "\n";
            f.file(u"proc/stat"_s, "cpu " + fields + "cpu0 " + fields);
        };
        advance(0);
        f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        About::GpuInfo card;
        card.driver = u"amdgpu"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        const auto base = u"sys/bus/pci/devices/"_s + card.pciAddress + u'/';
        f.file(base + u"drm/card0/dev"_s, "1:3");
        f.file(base + u"power/runtime_status"_s, "active");
        f.file(base + u"power/control"_s, "on");
        f.file(base + u"gpu_busy_percent"_s, "32");
        f.file(base + u"vcn_busy_percent"_s, "10");
        f.file(base + u"mem_info_vram_used"_s, "512");
        f.file(base + u"mem_info_vram_total"_s, "1024");
        QVERIFY(QFile::link(card.driver, f.paths.path(base + u"driver"_s)));
        int opens = 0, closes = 0, drains = 0;
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        w.m_machine = About::readMachineInfo(f.paths);
        w.m_machine->gpus = {card};
        auto clock = [&] { return About::CpuSampleTime{f.now, f.now}; };
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
        w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
        useNetworkFixture(w, f);
        w.m_makeNetworkWatcher = [&] {
            return std::make_unique<About::NetworkWatcher>(
                std::make_unique<NetworkEventTransport>(opens, closes, drains));
        };
        w.m_clockSettings->loaded = {};
        w.applySettings({false, Interval(period)});
        w.selectPage(page);
        w.updateSampling(true);
        w.refresh();
        QVERIFY(!w.recording() && !w.m_refreshActive && !w.m_timer->isActive());
        QCOMPARE(opens, 0);
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && w.m_firstResult && !w.m_refreshActive);
        QCOMPARE(w.m_timer->interval(), period);
        const auto &gpu = w.m_gpuStore.history(0);
        const auto *net = w.m_networkStore.series(2);
        QVERIFY(net && net->counters);
        const auto tick = [&](int ms) {
            advance(ms);
            w.refresh();
            settleSamples(w);
        };
        tick(period);
        tick(period);
        const int cpuCount = w.m_cpuHistory.size(), memoryCount = w.m_memoryHistory.size();
        const int gpuCount = gpu.size(), netCount = net->history.size();
        const auto id = w.m_timer->id();
        QSignalSpy started(&w.m_watcher, &QFutureWatcherBase::started);
        if (inFlight) {
            advance(period);
            w.refresh();
            w.m_watcher.waitForFinished(); // Hold delivery until after hiding.
        }
        if (method == 0)
            w.hide();
        else if (method == 1)
            w.showMinimized();
        else
            w.windowHandle()->setVisible(false);
        QTRY_VERIFY(!w.m_visibleSampling);
        QVERIFY(w.recording() && w.m_background && !w.m_samplingCadence);
        QCOMPARE(w.m_timer->id(), id);
        QCOMPARE(w.m_timer->interval(), period);
        settleSamples(w);
        if (!inFlight)
            QCOMPARE(started.size(), 0);
        QCOMPARE(w.m_cpuHistory.size(), cpuCount + inFlight);
        QCOMPARE(w.m_memoryHistory.size(), memoryCount + inFlight);
        QCOMPARE(gpu.size(), gpuCount + inFlight);
        QCOMPARE(net->history.size(), netCount + inFlight);
        QVERIFY(w.m_networkWatcher && w.m_networkNotifier);
        const auto apps = w.steadyStateCounters().memoryReadRequests;
        const auto wifi = f.wifiSocket->sent.size();
        PauseTrace trace{f.dir.path() + u'/', {}};
        ProcessReadTrace processes;
        processReadTrace = &processes;
        pauseTrace = &trace;
        const auto reset = qScopeGuard([] { pauseTrace = nullptr; processReadTrace = nullptr; });
        int deviceTicks = 0, elapsed = 0;
        for (int i = 0; i < 5; ++i) {
            trace.files.clear();
            const int ms = i == 0 ? period : 2000;
            tick(ms);
            elapsed += ms;
            QStringList expected{u"proc/stat"_s, u"proc/meminfo"_s};
            if (elapsed >= period * 85 / 100) {
                elapsed = 0;
                ++deviceTicks;
                expected << base + u"power/runtime_status"_s << base + u"power/control"_s
                         << base + u"mem_info_vram_used"_s << base + u"gpu_busy_percent"_s
                         << base + u"vcn_busy_percent"_s << u"sys/class/net/eth2/flags"_s
                         << u"sys/devices/pci/2/power/runtime_status"_s;
                QCOMPARE(w.m_watcher.result().task.kind, Kind::NetworkHistory);
            }
            QCOMPARE(trace.files, expected);
            QCOMPARE(w.m_timer->interval(), 2000);
            QCOMPARE(w.m_cpuHistory.size(), cpuCount + inFlight + i + 1);
            QCOMPARE(w.m_cpuHistory.last().cadenceMs, ms);
            QCOMPARE(w.m_memoryHistory.last().cadenceMs, ms);
            QCOMPARE(w.m_cpuHistory.last().p, 50.);
            QVERIFY(!w.m_cpuHistory.last().breakBefore && !w.m_memoryHistory.last().breakBefore);
            QCOMPARE(gpu.size(), gpuCount + inFlight + deviceTicks);
            QCOMPARE(net->history.size(), netCount + inFlight + deviceTicks);
            QVERIFY(!gpu.last().breakBefore && !net->history.last().breakBefore);
        }
        pauseTrace = nullptr;
        processReadTrace = nullptr;
        QCOMPARE(processes.walks, 0);
        QCOMPARE(w.steadyStateCounters().memoryReadRequests, apps);
        QCOMPARE(f.wifiSocket->sent.size(), wifi);
        const auto gpuPoints = gpu.size(), netPoints = net->history.size();
        // Observe the displayed graph before the first foreground result can replace it.
        std::optional<qint64> memoryEnd;
        if (page == Page::Memory) {
            connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [&] {
                memoryEnd = w.m_memoryPage->m_historyEnd;
            }, Qt::SingleShotConnection);
        }
        if (method == 2)
            w.windowHandle()->setVisible(true);
        else
            w.showNormal();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        if (page == Page::Memory)
            QCOMPARE(memoryEnd, w.m_memoryHistory.last().timeMs);
        QCOMPARE(w.m_timer->interval(), period);
        QCOMPARE(gpu.size(), gpuPoints);
        QCOMPARE(net->history.size(), netPoints);
        QCOMPARE(opens, 1);
        // Repeated immediate hide and restore cannot invent points or gaps.
        w.hide();
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        QCOMPARE(gpu.size(), gpuPoints);
        QCOMPARE(net->history.size(), netPoints);
        tick(period);
        QVERIFY(!w.m_cpuHistory.last().breakBefore && !w.m_memoryHistory.last().breakBefore);
        QVERIFY(!gpu.last().breakBefore && !net->history.last().breakBefore);
        if (page == Page::Memory) {
            w.setPageInterval(page, Interval::Paused);
            settleSamples(w);
            const auto frozenEnd = w.m_memoryPage->m_historyEnd;
            QVERIFY(frozenEnd);
            w.hide();
            QTRY_VERIFY(!w.m_visibleSampling);
            tick(2000);
            QVERIFY(w.m_memoryHistory.last().timeMs > *frozenEnd);
            w.show();
            QTRY_VERIFY(w.m_visibleSampling && !w.m_refreshActive);
            QCOMPARE(w.m_memoryPage->m_historyEnd, frozenEnd);
        }
        w.close();
        w.updateSampling(true);
        w.refresh();
        QVERIFY(!w.recording() && !w.m_timer->isActive() && !w.m_refreshActive);
        QCOMPARE(closes, 1);
        QVERIFY(!w.m_networkWatcher);
    }

    void launchHistories()
    {
        using namespace std::chrono_literals;
        using Page = Window::Page;
        using Kind = Window::SampleKind;
        using Interval = Window::PageInterval;
        qputenv("PTM_TEST_HELPER", "fast");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        for (bool late : {false, true}) {
            NetworkTestFixture::Fixture f;
            f.now = std::chrono::milliseconds(About::cpuHistoryTimeMs());
            f.device(u"eth2"_s, 2);
            f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
            f.file(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
            QVERIFY(QDir().mkpath(f.paths.path(u"usr/lib"_s)));
            QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                                f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
            int opens = 0;
            QList<Kind> tasks;
            Window w(f.paths);
            w.m_timer->disconnect(&w);
            w.m_clockSettings->loaded = {};
            w.m_machine = About::readMachineInfo(f.paths);
            w.m_machine->gpus.clear();
            QStringList status;
            for (int i = 0; i < 3; ++i) {
                About::GpuInfo card;
                card.driver = i ? u"i915"_s : u"amdgpu"_s;
                card.pciAddress = u"0000:0%1:00.0"_s.arg(i + 1);
                const auto base = u"sys/bus/pci/devices/"_s + card.pciAddress + u'/';
                status << base + u"power/runtime_status"_s;
                f.file(status.last(), i ? "suspended" : "active");
                f.file(base + u"drm/card%1/dev"_s.arg(i), "1:3");
                f.file(base + u"power/control"_s, "on");
                f.file(base + u"gpu_busy_percent"_s, "32");
                f.file(base + u"mem_info_vram_used"_s, "512");
                f.file(base + u"mem_info_vram_total"_s, "1024");
                QVERIFY(QFile::link(card.driver, f.paths.path(base + u"driver"_s)));
                w.m_machine->gpus << card;
            }
            auto clock = [&] { return About::CpuSampleTime{f.now, f.now}; };
            w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
            w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
            useNetworkFixture(w, f);
            w.m_makeNetworkWatcher = [&] {
                ++opens;
                return std::unique_ptr<About::NetworkWatcher>{};
            };
            connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [&] {
                tasks << w.m_watcher.future().result().task.kind;
            });
            if (!late)
                w.applySettings({false, Interval::HalfSecond});
            QVERIFY(!w.recordGpu() && !w.recordNetwork() && !opens);
            w.show();
            QTRY_VERIFY(w.m_firstResult && !w.m_refreshActive);
            if (late) {
                QCOMPARE(opens, 0);
                QVERIFY(w.m_gpuStore.history(0).isEmpty());
                QVERIFY(f.routeSocket->sent.isEmpty());
                w.showMinimized();
                QTRY_VERIFY(!w.m_visibleSampling && !w.recording());
                w.applySettings({false, Interval::HalfSecond});
                settleSamples(w);
            }
            QCOMPARE(opens, 1);
            QVERIFY(!w.m_networkPage && !w.m_gpuPage);
            QVERIFY(w.m_networkStore.series(2) && w.m_networkStore.series(2)->counters);
            for (int i = 0; i < 3; ++i) {
                QCOMPARE(w.m_gpuStore.history(i).size(), 1);
                QVERIFY(!w.m_gpuSessions[i].helper);
            }
            QCOMPARE(tasks.front(), Kind::Seed);
            QCOMPARE(tasks.last(), Kind::NetworkHistory);
            QVERIFY(!w.m_gpuHistoryPending);
            if (late) {
                w.showNormal();
                QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
                QCOMPARE(w.m_timer->interval(), 2000); // Applications stays at 2 s.
                QCOMPARE(w.pageInterval(Page::Gpu), Interval::HalfSecond);
            }
            w.selectPage(Page::Gpu);
            settleSamples(w);
            QCOMPARE(w.m_gpuPage->history(0).size(), 1);
            f.file(status[1], "active");
            f.file(status[2], "active");
            f.now += 500ms;
            f.rx += 1000;
            tasks.clear();
            w.refresh();
            settleSamples(w);
            QCOMPARE(tasks, (QList<Kind>{Kind::Regular, Kind::GpuHistory, Kind::NetworkHistory}));
            QCOMPARE(w.m_networkStore.series(2)->history.size(), 1);
            QVERIFY(!w.m_gpuHistoryPending);
            for (int i = 1; i < 3; ++i) {
                auto &helper = w.m_gpuSessions[i].helper;
                QVERIFY(helper);
                QTRY_VERIFY(helper->totals().latest.render.base);
            }
            QVERIFY(w.m_gpuSessions[1].helper != w.m_gpuSessions[2].helper);
            const auto run = w.m_gpuSessions[1].helper->totals().start;
            w.m_gpuPage->findChild<QComboBox *>()->setCurrentIndex(1);
            settleSamples(w);
            w.hide();
            QVERIFY(w.m_gpuSessions[1].helper->running() && w.m_gpuSessions[2].helper->running());
            f.now += 500ms;
            tasks.clear();
            w.refresh();
            settleSamples(w);
            QCOMPARE(tasks, (QList<Kind>{Kind::Regular, Kind::GpuHistory, Kind::NetworkHistory}));
            QCOMPARE(w.m_gpuBatch.size(), 3u);
            w.show();
            QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
            w.selectPage(Page::Network);
            settleSamples(w);
            QCOMPARE(w.m_networkPage->series(2)->history.size(), 2);
            QCOMPARE(w.m_gpuSessions[1].helper->totals().start, run);
            // Stagger a single card. A shared last-start time would read all or none.
            f.now += 100ms;
            w.m_gpuSessions[2].lastStart.reset();
            w.selectPage(Page::Memory);
            settleSamples(w);
            QCOMPARE(w.m_gpuBatch.size(), 1u);
            QCOMPARE(w.m_gpuBatch.front().index, 2);
            w.setPageInterval(Page::Network, Interval::Paused);
            settleSamples(w);
            w.setPageInterval(Page::Network, Interval::HalfSecond);
            settleSamples(w);
            QCOMPARE(opens, 2);
            QVERIFY(w.m_networkStore.series(2)->counters);
            w.setPageInterval(Page::Gpu, Interval::Paused);
            settleSamples(w);
            for (int i = 1; i < 3; ++i)
                QVERIFY(!w.m_gpuSessions[i].helper->running());
            w.setPageInterval(Page::Gpu, Interval::HalfSecond);
            w.refresh();
            settleSamples(w);
            for (int i = 1; i < 3; ++i)
                QTRY_VERIFY(w.m_gpuSessions[i].helper->running());
            w.hide();
            w.close();
            QVERIFY(!w.recordGpu() && !w.recordNetwork());
            for (int i = 1; i < 3; ++i)
                QVERIFY(!w.m_gpuSessions[i].helper->running());
            w.show();
            QTRY_VERIFY(w.recordGpu() && w.recordNetwork() && !w.m_refreshActive);
        }
    }

    void recordSwitches_data()
    {
        QTest::addColumn<int>("shown");
        QTest::addColumn<int>("graph");
        for (int page = 0; page < 7; ++page)
            for (int graph = 0; graph < 5; ++graph)
                QTest::addRow("page %d graph %d", page, graph) << page << graph;
    }

    // Off and on again while the window shows any page.
    void recordSwitches()
    {
        using Page = Window::Page;
        QFETCH(int, shown);
        QFETCH(int, graph);
        const auto page = Page(shown);
        const bool own = RecordFixture::Pages[graph] == page;
        const auto toggle = RecordFixture::Switches[graph];
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(page);
        r.tick(3);
        auto points = r.points();
        for (int count : points)
            QVERIFY(count >= 2);
        QCOMPARE(r.gaps(), QList({0, 0, 0, 0, 0}));

        QSignalSpy started(&w.m_watcher, &QFutureWatcherBase::started);
        const auto timer = w.m_timer->id();
        r.flip(toggle, false);
        QCOMPARE(started.size(), 0); // No seed, the running deadline stays.
        QCOMPARE(w.m_timer->id(), timer);
        QCOMPARE(bool(w.m_networkWatcher), graph != 2 || own);
        if (graph == 0)
            QCOMPARE(w.m_currentUsageSample.has_value(), own);
        r.trace.files.clear();
        const auto requests = r.f.routeSocket->sent.size();
        r.tick(3);
        auto more = QList({3, 3, 3, 3, 3});
        if (!own)
            more[graph] = 0;
        points = RecordFixture::plus(points, more);
        QCOMPARE(r.points(), points);
        QCOMPARE(r.gaps(), QList({0, 0, 0, 0, 0}));
        const bool lists = page == Page::Applications || page == Page::Processes;
        QCOMPARE(r.read(u"proc/stat"_s), graph != 0 || lists || own);
        QCOMPARE(r.read(u"proc/meminfo"_s), graph != 1 || page == Page::Applications || own);
        QCOMPARE(r.read(r.gpu + u"gpu_busy_percent"_s), graph != 3 || own);
        QCOMPARE(r.f.routeSocket->sent.size() > requests, graph != 2 || own);

        r.flip(toggle, true);
        QCOMPARE(w.m_timer->id(), timer);
        r.tick(3);
        more = {3, 3, 3, 3, 3};
        // The first reading only sets a new baseline for these.
        if (!own && (graph == 2 || graph == 4 || (graph == 0 && !lists)))
            more[graph] = 2;
        points = RecordFixture::plus(points, more);
        QCOMPARE(r.points(), points);
        auto gaps = QList({0, 0, 0, 0, 0});
        gaps[graph] = !own;
        QCOMPARE(r.gaps(), gaps);
        // Nothing is left behind that would break the graph again later (#418).
        for (auto next : {Page::Memory, Page::Applications, Page::Gpu, Page::Processes, Page::Network, Page::Disk, Page::Cpu}) {
            r.select(next);
            r.tick(2);
        }
        QCOMPARE(r.gaps(), gaps);
    }

    void recordOwnPage_data()
    {
        QTest::addColumn<int>("graph");
        for (int graph = 0; graph < 5; ++graph)
            QTest::addRow("graph %d", graph) << graph;
    }

    // With its switch off a graph records on its page and pauses on others.
    void recordOwnPage()
    {
        using Page = Window::Page;
        QFETCH(int, graph);
        const auto page = RecordFixture::Pages[graph];
        for (auto other : {Page::Applications, Page::Processes, graph == 1 ? Page::Cpu : Page::Memory}) {
            // The points lie behind the present, so the end of the graph shows
            // which of the two it follows.
            RecordFixture r(graph == 1 || graph == 3 ? 60000 : 0);
            auto &w = r.w;
            About::RecordGraphs record;
            record.*RecordFixture::Switches[graph] = false;
            w.applySettings({false, Window::PageInterval::TwoSeconds, record});
            r.open(page);
            r.tick(4);
            const auto points = r.points()[graph];
            QVERIFY(points >= 3);
            r.select(other);
            if (graph == 0)
                QVERIFY(!w.m_currentUsageSample);
            r.tick(3);
            QCOMPARE(r.points()[graph], points);
            const auto present = About::cpuHistoryTimeMs();
            w.selectPage(page);
            if (graph == 0)
                QVERIFY(!w.m_currentUsageSample); // The old usage never flashes.
            if (graph == 1)
                QVERIFY(w.m_memoryPage->m_historyEnd >= present); // Before the seed is back.
            if (graph == 2)
                QVERIFY(!w.m_networkStore.series(2)->rates);
            if (graph == 3)
                QVERIFY(w.m_gpuStore.m_cards[0].end >= present);
            settleSamples(w);
            r.tick(2);
            QCOMPARE(r.points()[graph], points + (graph == 3 ? 3 : 2)); // The GPU's seed is a point.
            QCOMPARE(r.gaps()[graph], 1);
        }
    }

    void recordHiddenSwitches_data() { recordSwitches_data(); }

    void recordHiddenSwitches()
    {
        using Page = Window::Page;
        using Kind = Window::SampleKind;
        QFETCH(int, shown);
        QFETCH(int, graph);
        const auto page = Page(shown);
        const bool own = RecordFixture::Pages[graph] == page;
        const auto toggle = RecordFixture::Switches[graph];
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(page);
        r.tick(3);
        r.flip(toggle, false);
        auto points = r.points();
        // The shown page counts as another page once the window is hidden.
        w.hide();
        QVERIFY(w.m_background && w.m_timer->isActive());
        r.trace.files.clear();
        r.tick(3);
        auto more = QList({3, 3, 3, 3, 3});
        more[graph] = 0;
        points = RecordFixture::plus(points, more);
        QCOMPARE(r.points(), points);
        QCOMPARE(r.gaps(), QList({0, 0, 0, 0, 0}));
        QCOMPARE(r.read(u"proc/stat"_s), graph != 0);
        QCOMPARE(r.read(u"proc/meminfo"_s), graph != 1);
        QCOMPARE(r.read(r.gpu + u"gpu_busy_percent"_s), graph != 3);
        QCOMPARE(bool(w.m_networkWatcher), graph != 2);
        r.showAgain();
        r.tick(2);
        auto gaps = QList({0, 0, 0, 0, 0});
        gaps[graph] = own;
        QCOMPARE(r.gaps(), gaps);

        // Without CPU and Memory there is no shared reading left.
        w.hide();
        r.set({false, false, true, true, true, true});
        QVERIFY(w.recording() && w.m_timer->isActive());
        r.tick(); // A graph just switched on needs its baseline.
        points = r.points();
        const auto before = r.gaps();
        r.trace.files.clear();
        r.tasks.clear();
        r.tick(3);
        QCOMPARE(r.points(), RecordFixture::plus(points, {0, 0, 3, 3, 3}));
        QCOMPARE(r.gaps()[3], before[3]);
        QCOMPARE(r.tasks, (QList<Kind>{Kind::GpuHistory, Kind::NetworkHistory, Kind::GpuHistory,
                                       Kind::NetworkHistory, Kind::GpuHistory, Kind::NetworkHistory}));
        QVERIFY(!r.read(u"proc/stat"_s) && !r.read(u"proc/meminfo"_s));

        // Nothing on: no timer, no watcher, no reads.
        r.set(NothingRecords);
        QVERIFY(!w.recording() && !w.m_timer->isActive() && !w.m_networkWatcher && !w.m_refreshActive);
        points = r.points();
        r.trace.files.clear();
        r.tasks.clear();
        r.tick(2);
        QCOMPARE(r.points(), points);
        QVERIFY(r.trace.files.isEmpty() && r.tasks.isEmpty());

        // One switch starts it again at once, without showing the window.
        r.flip(toggle, true);
        QVERIFY(w.m_background && w.m_timer->isActive());
        settleSamples(w);
        r.tick(3);
        for (int i = 0; i < 5; ++i)
            QCOMPARE(r.points()[i] > points[i], i == graph);
        // The last switch stops all of them.
        r.set({true, true, true, true, true, false});
        QVERIFY(!w.recording() && !w.m_timer->isActive() && !w.m_networkWatcher);
        r.flip(&About::RecordGraphs::hidden, true);
        QVERIFY(w.recording() && w.m_timer->isActive() && w.m_networkWatcher);
        settleSamples(w);
    }

    void recordPausedPages()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        for (int graph = 0; graph < 5; ++graph) {
            for (bool others : {false, true}) {
                const auto page = RecordFixture::Pages[graph];
                RecordFixture r;
                auto &w = r.w;
                w.applySettings({});
                r.open(page);
                r.tick(3);
                w.setPageInterval(page, Interval::Paused);
                settleSamples(w);
                r.tick(2);
                auto record = NothingRecords;
                if (others)
                    record = {true, true, true, true, true, true};
                record.*RecordFixture::Switches[graph] = false;
                r.set(record);
                settleSamples(w);
                const bool shared = graph < 2; // CPU and Memory go on behind their own page.
                QCOMPARE(w.recording(), shared || others);
                QCOMPARE(w.m_timer->isActive(), shared || others);
                if (graph == 1)
                    QVERIFY(w.m_memoryPage->m_frozenHistory);
                auto points = r.points();
                r.trace.files.clear();
                r.tick(2);
                QCOMPARE(r.points()[graph], points[graph] + (shared ? 2 : 0));
                if (!shared && !others)
                    QVERIFY(r.trace.files.isEmpty());

                // Hidden, it is a page like any other.
                points = r.points();
                w.hide();
                QCOMPARE(w.recording(), others);
                QCOMPARE(w.m_timer->isActive(), others);
                r.tick(2);
                QCOMPARE(r.points()[graph], points[graph]);
                r.showAgain();
                QCOMPARE(w.recording(), shared || others);
                r.tick(3);
                if (shared) {
                    QVERIFY(r.points()[graph] >= points[graph] + 2);
                    QCOMPARE(r.gaps()[graph], 1);
                    if (graph == 1)
                        QVERIFY(w.m_memoryPage->m_frozenHistory);
                }
                // Another graph's switch starts a stopped timer.
                const int next = graph == 0 ? 1 : 0;
                r.flip(RecordFixture::Switches[next], true);
                QVERIFY(w.recording() && w.m_timer->isActive());
                settleSamples(w);
                points = r.points();
                r.tick(2);
                // Joining readings that already run, CPU first needs its baseline.
                QCOMPARE(r.points()[next], points[next] + (graph == 1 && !others ? 1 : 2));
                QCOMPARE(r.gaps()[next], others ? 0 : 1);
                w.selectPage(Page::Applications);
                settleSamples(w);
                r.tick(2);
                QCOMPARE(r.gaps()[next], others ? 0 : 1);
            }
        }
    }

    // A stop resets the CPU baseline at the next seed. If that seed reads no
    // usage, the reset must not wait for a later page change (#418).
    void recordResetNotKept()
    {
        using Page = Window::Page;
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Network);
        r.tick(3);
        r.set({false, false, true, true, true, false});
        w.hide();
        QVERIFY(!w.recording());
        w.setPageInterval(Page::Network, Window::PageInterval::Paused);
        r.showAgain();
        QVERIFY(w.m_background);
        r.tick(2);
        QCOMPARE(r.gaps()[3], 1);
        r.flip(&About::RecordGraphs::cpu, true);
        r.tick(4);
        QCOMPARE(r.gaps()[0], 1);
        for (auto page : {Page::Memory, Page::Cpu, Page::Applications}) {
            r.select(page);
            r.tick(3);
        }
        QCOMPARE(r.gaps()[0], 1);
        QCOMPARE(r.gaps()[3], 1);
    }

    // A switch turned off while its reading is on the way drops that reading.
    void recordInFlight()
    {
        using Page = Window::Page;
        using Kind = Window::SampleKind;
        for (auto page : {Page::Applications, Page::Network, Page::Gpu, Page::Disk}) {
            RecordFixture r;
            auto &w = r.w;
            w.applySettings({});
            r.open(page);
            r.tick(3);
            auto points = r.points();
            r.advance();
            w.refresh();
            w.m_watcher.waitForFinished();
            r.set({false, false, true, true, true, true});
            settleSamples(w);
            QCOMPARE(r.points(), RecordFixture::plus(points, {0, 0, 1, 1, 1}));
            r.set({});
            r.tick(3);
            QCOMPARE(r.gaps(), QList({1, 1, 0, 0, 0}));
        }
        // A page's own reading that comes back after hiding still counts for
        // that page, with or without the shared CPU and Memory reading.
        for (int graph : {2, 3, 4}) {
            for (bool shared : {false, true}) {
                RecordFixture r;
                auto &w = r.w;
                w.applySettings({});
                r.set({shared, shared, true, true, true, true});
                r.open(RecordFixture::Pages[graph]);
                r.tick(3);
                const auto points = r.points();
                r.advance();
                w.refresh();
                w.m_watcher.waitForFinished();
                w.hide();
                settleSamples(w);
                QCOMPARE(r.points(), RecordFixture::plus(points, {shared, shared, 1, 1, 1}));
                r.tick(2);
                QCOMPARE(r.points(), RecordFixture::plus(points, {3 * shared, 3 * shared, 3, 3, 3}));
                QCOMPARE(r.gaps(), QList({0, 0, 0, 0, 0}));
            }
        }
        for (int graph : {2, 3}) {
            RecordFixture r;
            auto &w = r.w;
            w.applySettings({});
            r.open(Page::Applications);
            r.tick(3);
            const auto points = r.points();
            r.advance();
            w.refresh();
            const auto kind = graph == 2 ? Kind::NetworkHistory : Kind::GpuHistory;
            for (int i = 0; i < 8 && !(graph == 2 ? w.m_networkHistoryActive : w.m_gpuHistoryActive); ++i) {
                w.m_watcher.waitForFinished();
                QCoreApplication::sendPostedEvents(&w.m_watcher);
            }
            QVERIFY(w.m_refreshActive);
            r.flip(RecordFixture::Switches[graph], false);
            QVERIFY(w.m_stop.stop_requested());
            settleSamples(w);
            QVERIFY(r.tasks.contains(kind));
            QCOMPARE(r.points()[graph], points[graph]);
            QCOMPARE(r.points()[0], points[0] + 1);
            if (graph == 2) // Read by the same task, and not stopped with it.
                QCOMPARE(r.points()[4], points[4] + 1);
            r.flip(RecordFixture::Switches[graph], true);
            r.tick(3);
            QCOMPARE(r.gaps()[graph], 1);
        }
    }

    // Off and on again during one reading: it started before the pause, so its
    // result counts for the other graphs only (#434).
    void recordSwitchedTwice()
    {
        using Page = Window::Page;
        for (auto page : {Page::Applications, Page::Gpu, Page::Disk}) {
            for (int graph : {0, 1, 4}) {
                RecordFixture r;
                auto &w = r.w;
                w.applySettings({});
                r.open(page);
                r.tick(3);
                const auto points = r.points();
                r.advance();
                w.refresh();
                w.m_watcher.waitForFinished();
                r.flip(RecordFixture::Switches[graph], false);
                r.flip(RecordFixture::Switches[graph], true);
                settleSamples(w);
                const bool own = RecordFixture::Pages[graph] == page; // Goes on without the switch.
                auto more = QList({1, 1, 1, 1, 1});
                more[graph] = own;
                QCOMPARE(r.points(), RecordFixture::plus(points, more));
                QVERIFY(w.m_currentUsageSample.has_value() == (graph != 0));
                r.tick(2);
                auto gaps = QList({0, 0, 0, 0, 0});
                gaps[graph] = !own;
                QCOMPARE(r.gaps(), gaps);
            }
        }
        // The Network page's own reading, finished after hiding. As the new
        // baseline it would count the bytes of the pause.
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Network);
        r.tick(3);
        const auto points = r.points()[2];
        r.advance();
        w.refresh();
        w.m_watcher.waitForFinished();
        w.hide();
        r.flip(&About::RecordGraphs::network, false);
        r.f.rx += 1000000;
        r.flip(&About::RecordGraphs::network, true);
        settleSamples(w);
        QVERIFY(w.m_networkResyncPending);
        r.tick(); // Baseline
        QCOMPARE(r.points()[2], points);
        r.tick();
        QCOMPARE(r.points()[2], points + 1);
        QCOMPARE(w.m_networkStore.series(2)->rates->receiveBps, 8000.);
        QCOMPARE(r.gaps()[2], 1);
    }

    // Memory is on again, but its last point is still from before the pause
    // (#435). A Paused view stays where it was.
    void recordMemoryReturn()
    {
        using Page = Window::Page;
        for (bool paused : {false, true}) {
            RecordFixture r(60000);
            auto &w = r.w;
            w.applySettings({});
            r.open(Page::Memory);
            r.tick(3);
            r.select(Page::Applications);
            r.flip(&About::RecordGraphs::memory, false);
            r.tick(5);
            r.flip(&About::RecordGraphs::memory, true);
            if (paused)
                w.setPageInterval(Page::Memory, Window::PageInterval::Paused);
            const auto present = About::cpuHistoryTimeMs();
            w.selectPage(Page::Memory);
            QCOMPARE(w.m_memoryPage->m_historyEnd >= present, !paused);
            if (paused)
                QCOMPARE(*w.m_memoryPage->m_historyEnd, w.m_memoryHistory.last().timeMs);
            settleSamples(w);
        }
    }

    // Nothing but the GPU switch, and no card that can record: no timer (#436).
    void recordWithoutCard()
    {
        using Page = Window::Page;
        qputenv("PTM_TEST_HELPER", "fast");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        for (const auto &driver : {QString(), u"xe"_s, u"amdgpu"_s, u"i915"_s}) {
            for (bool late : {false, true}) {
                RecordFixture r;
                auto &w = r.w;
                if (driver.isEmpty())
                    w.m_machine->gpus.clear();
                else
                    w.m_machine->gpus[0].driver = driver;
                w.m_gpuCollector = std::make_unique<About::GpuCollector>(
                    r.f.paths, w.m_machine->gpus, [&r] { return About::CpuSampleTime{r.f.now, r.f.now}; });
                QVERIFY(QDir().mkpath(r.f.paths.path(u"usr/lib"_s)));
                QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                                    r.f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
                bool can = driver == u"amdgpu"_s || driver == u"i915"_s;
                w.applySettings({false, Window::PageInterval::TwoSeconds, {false, false, false, false, true, true}});
                if (late) {
                    // The first result comes while hidden and still finds the cards.
                    w.showMinimized();
                    QTRY_VERIFY(w.m_firstResult && !w.m_refreshActive);
                } else {
                    r.open(Page::Applications);
                    w.hide();
                }
                settleSamples(w);
                QCOMPARE(w.recording(), can);
                QCOMPARE(w.m_timer->isActive(), can);
                if (driver == u"i915"_s) { // Its helper fails: per-app usage only.
                    w.chooseIntel(0, About::IntelSource::Apps, true);
                    can = false;
                    QVERIFY(!w.recording() && !w.m_timer->isActive());
                }
                // Any other graph goes on as before.
                r.flip(&About::RecordGraphs::memory, true);
                QVERIFY(w.recording() && w.m_timer->isActive());
                settleSamples(w);
                r.flip(&About::RecordGraphs::memory, false);
                QCOMPARE(w.m_timer->isActive(), can);
                // The page itself still reads its card.
                w.showNormal();
                w.selectPage(Page::Gpu);
                QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
                QVERIFY(w.m_timer->isActive());
                w.setPageInterval(Page::Gpu, Window::PageInterval::Paused);
                settleSamples(w);
                QVERIFY(!w.m_timer->isActive());
            }
        }
    }

    // The first tick after hiding still comes at the page's fast interval.
    // Uncovering the window before the 2 s one that follows leaves no gap.
    void recordFastRestore()
    {
        using Page = Window::Page;
        for (auto page : {Page::Network, Page::Gpu, Page::Disk}) {
            for (bool flight : {false, true}) {
                RecordFixture r;
                auto &w = r.w;
                w.applySettings({false, Window::PageInterval::HalfSecond});
                r.open(page);
                r.tick(4, 500);
                r.advance(500);
                if (flight) {
                    w.refresh(); // This page's own reading is under way.
                    w.m_watcher.waitForFinished();
                }
                w.hide();
                if (!flight)
                    w.refresh();
                settleSamples(w);
                r.advance(1900);
                // Without the event loop the window is still exposed, so it
                // becomes visible in one step, like a covered one.
                w.show();
                QVERIFY(w.m_visibleSampling);
                settleSamples(w);
                r.tick(3, 500);
                QCOMPARE(r.gaps(), QList({0, 0, 0, 0, 0}));
            }
        }
    }

    // A longer interval chosen during a reading, and a shorter one before the
    // next: the reading in between was never late.
    void recordIntervalInFlight()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        RecordFixture r;
        auto &w = r.w;
        w.applySettings({});
        r.open(Page::Processes);
        r.tick(3);
        r.advance();
        w.refresh();
        const auto running = [&w] { return w.m_networkHistoryActive; };
        for (int i = 0; i < 8 && !running(); ++i) {
            w.m_watcher.waitForFinished();
            QCoreApplication::sendPostedEvents(&w.m_watcher);
        }
        QVERIFY(running());
        w.applySettings({false, Interval::FiveSeconds});
        settleSamples(w);
        const auto points = r.points()[2];
        r.tick(2);
        QCOMPARE(r.points()[2], points); // Not due yet.
        w.applySettings({false, Interval::OneSecond});
        r.tick(2);
        QCOMPARE(r.points()[2], points + 2);
        QCOMPARE(r.gaps(), QList({0, 0, 0, 0, 0}));
    }

    // Until the settings are loaded nothing counts as switched on.
    void recordLateSettings()
    {
        using Page = Window::Page;
        for (bool on : {false, true}) {
            RecordFixture r;
            auto &w = r.w;
            r.open(Page::Applications);
            QTRY_VERIFY(w.m_firstResult && !w.m_refreshActive);
            r.tick(2);
            QCOMPARE(r.points(), QList({0, 0, 0, 0, 0}));
            for (bool loaded : {false, true}) {
                if (loaded)
                    r.set(NothingRecords);
                settleSamples(w);
                r.trace.files.clear();
                r.select(Page::Processes);
                r.tick(2);
                QVERIFY(!r.read(u"proc/meminfo"_s));
                r.select(Page::Cpu);
                r.tick(2);
                QVERIFY(!r.read(u"proc/meminfo"_s));
                r.trace.files.clear();
                r.select(Page::Memory);
                r.tick(2);
                QVERIFY(r.read(u"proc/meminfo"_s) && !r.read(u"proc/stat"_s));
                QVERIFY(!r.read(r.gpu + u"gpu_busy_percent"_s) && r.f.routeSocket->sent.isEmpty());
                QVERIFY(!w.m_networkWatcher && r.opens == 0);
                QCOMPARE(r.points(), loaded ? QList({4, 4, 0, 0, 0}) : QList({2, 2, 0, 0, 0}));
                w.hide();
                QVERIFY(!w.recording() && !w.m_timer->isActive());
                r.showAgain();
                r.select(Page::Applications);
            }
            if (on) {
                r.set({});
                r.tick(3);
                for (int count : r.points())
                    QVERIFY(count >= 2);
            }
        }
        // Loaded between show and the first expose, the window isn't taken
        // for a hidden one. Its first reading belongs to the page.
        for (bool hide : {false, true}) {
            RecordFixture r;
            auto &w = r.w;
            w.show();
            QVERIFY(!w.windowHandle()->isExposed());
            if (hide)
                w.hide();
            w.applySettings({});
            QCOMPARE(w.recording(), hide);
            QCOMPARE(w.m_refreshActive, hide);
            QTRY_VERIFY(w.m_firstResult && !w.m_refreshActive);
            QCOMPARE(w.m_background, hide);
            QCOMPARE(w.m_appHardwareApplied, !hide);
        }
        // Loaded with a mix of switches before the window shows, the first
        // reading is hidden and has nothing but the machine to read.
        for (bool disk : {false, true}) {
            RecordFixture r;
            auto &w = r.w;
            w.applySettings({false, Window::PageInterval::TwoSeconds, {false, false, disk, !disk, false, true}});
            w.showMinimized();
            // Disk waits for the first list.
            QTRY_VERIFY(w.m_firstResult && w.m_background && !w.m_refreshActive);
            QVERIFY(!r.read(u"proc/stat"_s) && !r.read(u"proc/meminfo"_s));
            r.tick(3);
            QVERIFY(!r.read(u"proc/stat"_s) && !r.read(u"proc/meminfo"_s) && !r.read(r.gpu + u"gpu_busy_percent"_s));
            // The disks are listed after that first reading, which starts them.
            const int points = disk ? r.points()[4] : 0;
            QVERIFY(!disk || points == 2 || points == 3);
            QCOMPARE(r.points(), disk ? QList({0, 0, 0, 0, points}) : QList({0, 0, 3, 0, 0}));
            QCOMPARE(r.opens, !disk);
        }
    }

    // With the GPU switch off only the selected card is read, on its page.
    void recordGpuCards()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using Kind = Window::SampleKind;
        qputenv("PTM_TEST_HELPER", "fast");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        NetworkTestFixture::Fixture f;
        f.now = std::chrono::milliseconds(About::cpuHistoryTimeMs());
        f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.file(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        QVERIFY(QDir().mkpath(f.paths.path(u"usr/lib"_s)));
        QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                            f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        w.m_clockSettings->loaded = {};
        w.setPageInterval(Page::Network, Interval::Paused);
        w.m_machine = About::readMachineInfo(f.paths);
        w.m_machine->gpus.clear();
        for (int i = 0; i < 3; ++i) {
            About::GpuInfo card;
            card.driver = i ? u"i915"_s : u"amdgpu"_s;
            card.pciAddress = u"0000:0%1:00.0"_s.arg(i + 1);
            const auto base = u"sys/bus/pci/devices/"_s + card.pciAddress + u'/';
            f.file(base + u"power/runtime_status"_s, "active");
            f.file(base + u"drm/card%1/dev"_s.arg(i), "1:3");
            f.file(base + u"power/control"_s, "on");
            f.file(base + u"gpu_busy_percent"_s, "32");
            f.file(base + u"mem_info_vram_used"_s, "512");
            f.file(base + u"mem_info_vram_total"_s, "1024");
            QVERIFY(QFile::link(card.driver, f.paths.path(base + u"driver"_s)));
            w.m_machine->gpus << card;
        }
        const auto clock = [&] { return About::CpuSampleTime{f.now, f.now}; };
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine, clock);
        w.m_gpuCollector = std::make_unique<About::GpuCollector>(f.paths, w.m_machine->gpus, clock);
        QList<Kind> tasks;
        connect(&w.m_watcher, &QFutureWatcherBase::started, &w, [&] {
            tasks << w.m_watcher.future().result().task.kind;
        });
        const auto running = [&] {
            QList<bool> out;
            for (const auto &session : w.m_gpuSessions)
                out << (session.helper && session.helper->running());
            return out;
        };
        const auto tick = [&] {
            f.now += std::chrono::milliseconds(2000);
            w.refresh();
            settleSamples(w);
        };
        About::RecordGraphs record;
        record.gpu = false;
        w.applySettings({false, Interval::TwoSeconds, record});
        w.show();
        QTRY_VERIFY(w.m_firstResult && !w.m_refreshActive);
        tick();
        QVERIFY(!tasks.contains(Kind::GpuHistory));
        QCOMPARE(running(), QList({false, false, false}));
        w.selectPage(Page::Gpu);
        settleSamples(w);
        tick();
        QCOMPARE(w.m_gpuStore.history(0).size(), 2);
        QVERIFY(!tasks.contains(Kind::GpuHistory));
        QCOMPARE(running(), QList({false, false, false}));
        auto *cards = w.m_gpuPage->findChild<QComboBox *>();
        QVERIFY(cards);
        cards->setCurrentIndex(1);
        settleSamples(w);
        QCOMPARE(running(), QList({false, true, false}));
        tick();
        QCOMPARE(w.m_gpuStore.history(0).size(), 2);
        // Back on the first card, its graph ends at the present at once.
        w.m_gpuStore.m_cards[0].end = 0;
        const auto present = About::cpuHistoryTimeMs();
        cards->setCurrentIndex(0);
        QVERIFY(w.m_gpuStore.m_cards[0].end >= present);
        settleSamples(w);
        QCOMPARE(w.m_gpuStore.history(0).size(), 3);
        cards->setCurrentIndex(1);
        settleSamples(w);
        cards->setCurrentIndex(2);
        settleSamples(w);
        QCOMPARE(running(), QList({false, false, true}));
        w.selectPage(Page::Memory);
        settleSamples(w);
        QCOMPARE(running(), QList({false, false, false}));
        tick();
        QVERIFY(!tasks.contains(Kind::GpuHistory));
        w.selectPage(Page::Gpu);
        settleSamples(w);
        QCOMPARE(running(), QList({false, false, true}));
        const auto selected = w.m_gpuSessions[2].helper->totals().start;

        // On: every card joins at the next reading. Off: only the others stop.
        record.gpu = true;
        w.applySettings({false, Interval::TwoSeconds, record});
        tick();
        QVERIFY(tasks.contains(Kind::GpuHistory));
        QCOMPARE(running(), QList({false, true, true}));
        QCOMPARE(w.m_gpuStore.history(0).size(), 4);
        QVERIFY(w.m_gpuStore.history(0).last().breakBefore);
        record.gpu = false;
        w.applySettings({false, Interval::TwoSeconds, record});
        QCOMPARE(running(), QList({false, false, true}));
        QCOMPARE(w.m_gpuSessions[2].helper->totals().start, selected);
        tasks.clear();
        tick();
        QVERIFY(!tasks.contains(Kind::GpuHistory));
        QCOMPARE(w.m_gpuStore.history(0).size(), 4);

        w.hide();
        QVERIFY(w.recording());
        QCOMPARE(running(), QList({false, false, false}));
        tick();
        QVERIFY(!tasks.contains(Kind::GpuHistory));
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        QCOMPARE(running(), QList({false, false, true}));
        w.setPageInterval(Page::Gpu, Interval::Paused);
        settleSamples(w);
        QCOMPARE(running(), QList({false, false, false}));
        w.selectPage(Page::Applications);
        record.gpu = true;
        w.applySettings({false, Interval::TwoSeconds, record});
        settleSamples(w);
        tick();
        QCOMPARE(running(), QList({false, false, false})); // Paused wins over the switch.
    }

    void gpuHelperBadOutput_data()
    {
        QTest::addColumn<bool>("shown");
        QTest::newRow("gpu page") << true;
        QTest::newRow("background") << false;
    }

    // Bad output is found while a sample is being prepared. The failure must
    // come afterwards, and the sample's result must be dropped.
    void gpuHelperBadOutput()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        QFETCH(bool, shown);
        qputenv("PTM_TEST_HELPER", "bad");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        About::GpuInfo card;
        card.driver = u"i915"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        const auto base = u"sys/bus/pci/devices/"_s + card.pciAddress + u'/';
        f.write(base + u"power/runtime_status"_s, "active");
        f.write(base + u"drm/card0/dev"_s, "1:3");
        QVERIFY(QFile::link(card.driver, f.paths.path(base + u"driver"_s)));
        QVERIFY(QDir().mkpath(f.paths.path(u"usr/lib"_s)));
        QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                            f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
        Window w(f.paths);
        w.m_timer->disconnect(&w);
        w.m_clockSettings->loaded = {};
        w.setPageInterval(Page::Network, Interval::Paused);
        w.m_machine = About::readMachineInfo(f.paths);
        w.m_machine->gpus = {card};
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine);
        w.applySettings({false, Interval::TwoSeconds});
        w.selectPage(shown ? Page::Gpu : Page::Memory);
        w.show();
        QTRY_VERIFY(w.m_firstResult && w.m_samplingCadence && !w.m_refreshActive);
        QTRY_VERIFY(w.m_gpuSessions.size() && w.m_gpuSessions[0].helper && !w.m_refreshActive);
        auto &session = w.m_gpuSessions[0];
        QTRY_COMPARE(session.helper->findChild<QProcess *>()->state(), QProcess::Running);
        QTest::qWait(100);
        QVERIFY(session.helper->running() && !w.m_gpuStore.choice(0).failed);
        const auto visit = session.visit;
        session.lastStart.reset();
        w.refresh();
        if (shown) {
            QVERIFY(w.m_refreshActive && session.helper->running());
            QCOMPARE(session.visit, visit);
        }
        QTRY_VERIFY(w.m_gpuStore.choice(0).failed);
        QVERIFY(session.visit > visit);
        settleSamples(w);
        QVERIFY(!session.helper->running());
        QCOMPARE(w.m_gpuStore.choice(0).source, About::IntelSource::Apps);
        w.refresh();
        settleSamples(w);
        QVERIFY(!session.helper->running());
        QTRY_VERIFY(session.helper->findChildren<QProcess *>().isEmpty());
        if (shown)
            QCOMPARE(w.m_gpuPage->findChild<QWidget *>(u"gpuPlot0"_s)->accessibleName(), u"App usage"_s);
    }

    void quitSeveralHelpers()
    {
        qputenv("PTM_TEST_HELPER", "ignore");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        Fixture fixture;
        auto window = std::make_unique<Window>(fixture.paths);
        window->m_gpuSessions.resize(3);
        QList<qint64> children;
        About::GpuInfo card;
        card.driver = u"i915"_s;
        for (auto &session : window->m_gpuSessions) {
            card.pciAddress = u"0000:0%1:00.0"_s.arg(children.size() + 1);
            session.helper = std::make_unique<About::GpuHelper>();
            session.helper->start(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s, card);
            QTRY_VERIFY(session.helper->totals().received);
            children << session.helper->findChild<QProcess *>()->processId();
        }
        QElapsedTimer elapsed;
        elapsed.start();
        window.reset();
        // All cards share one graceful and one forced shutdown deadline.
        QVERIFY2(elapsed.elapsed() < 2500, qPrintable(QString::number(elapsed.elapsed())));
        for (auto pid : children) {
            QVERIFY(pid > 0);
            QCOMPARE(waitpid(pid, nullptr, WNOHANG), -1);
            QCOMPARE(errno, ECHILD);
        }
    }

    void gpuHistoryHelper()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using Source = About::IntelSource;
        qputenv("PTM_TEST_HELPER", "fast");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        for (bool installed : {false, true}) {
            Fixture f;
            f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
            f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
            const auto base = u"sys/bus/pci/devices/0000:01:00.0/"_s;
            const auto status = base + u"power/runtime_status"_s;
            f.write(status, "suspended");
            f.write(base + u"drm/card0/dev"_s, "1:3");
            QVERIFY(QFile::link(u"i915"_s, f.paths.path(base + u"driver"_s)));
            if (installed) {
                QVERIFY(QDir().mkpath(f.paths.path(u"usr/lib"_s)));
                QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                                    f.paths.path(u"usr/lib/ksystemstats_intel_helper"_s)));
            }
            auto window = std::make_unique<Window>(f.paths);
            stopWhenHidden(*window);
            auto &w = *window;
            w.setPageInterval(Page::Network, Interval::Paused);
            w.m_machine = About::readMachineInfo(f.paths);
            About::GpuInfo card;
            card.driver = u"i915"_s;
            card.pciAddress = u"0000:01:00.0"_s;
            w.m_machine->gpus = {card};
            w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *w.m_machine);
            w.m_timer->disconnect(&w);
            w.show();
            QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
            QVERIFY(w.m_gpuCollector && !w.m_gpuPage);
            w.refresh(); // Leave before dispatching another GPU task.
            w.selectPage(Page::Gpu);
            w.selectPage(Page::Memory);
            QVERIFY(w.m_gpuCollector);
            QTRY_VERIFY(!w.m_refreshActive);
            auto *p = w.m_gpuPage;
            QVERIFY(w.m_gpuCollector && !w.m_gpuSessions[0].helper);
            if (!installed) {
                QVERIFY(p->choice().missing);
                QCOMPARE(p->choice().source, Source::Apps);
                w.refresh();
                QTRY_VERIFY(!w.m_refreshActive);
                QCOMPARE(w.m_watcher.result().task.kind, Window::SampleKind::Regular);
                continue;
            }
            QCOMPARE(p->history(0).last().values[0].value_or(1), 0);
            w.setPageInterval(Page::Memory, Interval::Paused);
            QTRY_VERIFY(!w.m_refreshActive);
            f.write(status, "active");
            w.refresh();
            QTRY_VERIFY(w.m_gpuSessions[0].helper && w.m_gpuSessions[0].helper->totals().latest.render.base);
            auto *helper = w.m_gpuSessions[0].helper.get();
            const auto run = helper->totals().start;
            w.selectPage(Page::Gpu);
            QTRY_VERIFY(!w.m_refreshActive);
            w.selectPage(Page::Cpu);
            QTRY_VERIFY(!w.m_refreshActive);
            f.write(status, "suspended");
            w.refresh();
            QTRY_VERIFY(!w.m_refreshActive);
            QCOMPARE(p->history(0).last().values[0].value_or(1), 0);
            f.write(status, "active");
            QTest::qWait(120);
            w.refresh();
            QTRY_VERIFY(!w.m_refreshActive);
            QCOMPARE(p->history(0).last().values[0].value_or(0), 35);
            QCOMPARE(helper->totals().start, run);
            w.setCpuInterval(Interval::Paused);
            QTRY_VERIFY(!w.m_refreshActive);
            QVERIFY(helper->running());
            QCOMPARE(helper->totals().start, run);
            w.hide();
            QTRY_VERIFY(!helper->running());
            w.show();
            QTRY_VERIFY(helper->totals().received);
            QVERIFY(w.m_background && helper->running());
            QVERIFY(helper->totals().start != run);
            w.setPageInterval(Page::Gpu, Interval::Paused);
            QVERIFY(!helper->running());
            w.setPageInterval(Page::Gpu, Interval::TwoSeconds);
            w.refresh();
            QTRY_VERIFY(helper->totals().received);
            auto child = [&] {
                for (auto *process : helper->findChildren<QProcess *>())
                    if (process->state() == QProcess::Running)
                        return process;
                return static_cast<QProcess *>(nullptr);
            };
            QTRY_VERIFY(helper->findChildren<QProcess *>().size() == 1 && child());
            child()->terminate(); // Our own fake helper.
            QTRY_VERIFY(p->choice().failed);
            QVERIFY(p->history(0).isEmpty());
            QCOMPARE(p->choice().source, Source::Apps);
            w.refresh();
            QTRY_VERIFY(!w.m_refreshActive);
            QCOMPARE(w.m_watcher.result().task.kind, Window::SampleKind::Regular);
            w.selectPage(Page::Gpu);
            QTRY_VERIFY(!w.m_refreshActive);
            QVERIFY(p->findChild<QLabel *>(u"gpuUsage"_s)->toolTip().contains(u"stopped working"));
            w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
            QTRY_VERIFY(helper->totals().received);
            w.selectPage(Page::Network);
            QTRY_VERIFY(!w.m_refreshActive && child());
            auto pid = child()->processId();
            window.reset();
            QVERIFY(!QFile::exists(u"/proc/%1"_s.arg(pid)));
        }
    }

    void gpuSampling()
    {
        using Page = Window::Page;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1048576 kB\nMemAvailable: 600000 kB\n");
        auto stat = [&](int tick) {
            const auto counters = QByteArray::number(tick) + " 0 0 100\n";
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat(100);
        for (int i : {1, 2}) {
            const auto path = u"sys/bus/pci/devices/0000:0%1:00.0/"_s.arg(i);
            fixture.write(path + u"class"_s, "0x030000");
            fixture.write(path + u"vendor"_s, "0x1002");
            fixture.write(path + u"device"_s, "0x7550");
            fixture.write(path + u"power/runtime_status"_s, "suspended\n");
            fixture.write(path + u"gpu_busy_percent"_s, QByteArray::number(i * 10));
            fixture.write(path + u"vcn_busy_percent"_s, "0");
            fixture.write(path + u"mem_info_vram_used"_s, "1024");
            fixture.write(path + u"mem_info_vram_total"_s, "2048");
            const auto hw = path + u"hwmon/hwmon1/"_s;
            fixture.write(hw + u"name"_s, "amdgpu");
            fixture.write(hw + u"temp1_label"_s, "edge");
            fixture.write(hw + u"temp1_input"_s, "43000");
            fixture.write(hw + u"freq1_label"_s, "sclk");
            fixture.write(hw + u"freq1_input"_s, "1300000000");
            const auto card = u"card%1"_s.arg(i);
            QVERIFY(QDir().mkpath(fixture.paths.path(path + u"drm/"_s + card)));
            QVERIFY(QFile::link(u"amdgpu"_s, fixture.paths.path(path + u"driver"_s)));
            auto drm = fixture.paths.path(u"sys/class/drm/"_s + card);
            QVERIFY(QDir().mkpath(drm));
            QVERIFY(QFile::link(fixture.paths.path(path.chopped(1)), drm + u"/device"_s));
        }
        NetworkReadTrace trace;
        for (auto [name, inode] : {std::pair{u"proc/stat"_s, &trace.stat},
                                  std::pair{u"proc/meminfo"_s, &trace.meminfo}}) {
            struct stat info{};
            QCOMPARE(::stat(QFile::encodeName(fixture.paths.path(name)).constData(), &info), 0);
            *inode = info.st_ino;
        }
        networkReadTrace = &trace;
        const auto clearTrace = qScopeGuard([] { networkReadTrace = nullptr; });
        struct Files final : About::GpuFiles {
            QSemaphore started, resume;
            bool hold = false;
            QHash<int, QString> cards;
            int reads = 0;
            int open(const char *path) override
            {
                const int fd = GpuFiles::open(path);
                if (fd >= 0 && QByteArrayView(path).endsWith("runtime_status"))
                    cards[fd] = QByteArrayView(path).contains("01:00") ? u"1"_s : u"2"_s;
                return fd;
            }
            void close(int fd) override
            {
                cards.remove(fd);
                GpuFiles::close(fd);
            }
            int read(int fd, char *data, size_t n) override
            {
                ++reads;
                if (cards.contains(fd)) {
                    networkReadTrace.load()->calls << cards[fd];
                    if (std::exchange(hold, false)) {
                        started.release();
                        resume.tryAcquire(1, 5000);
                    }
                }
                return GpuFiles::read(fd, data, n);
            }
        } files;
        Window window(fixture.paths);
        stopWhenHidden(window);
        // Keep task-order assertions specific to the GPU pipeline.
        window.setPageInterval(Page::Network, Window::PageInterval::Paused);
        window.m_gpuFiles = &files;
        window.m_timer->disconnect(&window);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        QCOMPARE(window.m_machine->gpus.size(), 2);
        QVERIFY(!window.m_gpuPage && window.m_gpuCollector);
        QCOMPARE(files.reads, 2);
        // Advance a deterministic clock to exercise due seeds without sleeping.
        auto now = std::chrono::milliseconds(About::cpuHistoryTimeMs());
        auto clock = [&] { return About::CpuSampleTime{now, now}; };
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine, clock);
        window.m_gpuCollector = std::make_unique<About::GpuCollector>(fixture.paths, window.m_machine->gpus, clock, &files);
        const auto opening = window.size();
        auto *rail = window.findChild<QListWidget *>();
        QVERIFY(!rail->item(6)->icon().isNull());
        trace.calls.clear();
        window.openSettingsMenu();
        QTest::keyClick(window.m_settingsMenu, Qt::Key_7, Qt::ControlModifier);
        QCOMPARE(window.m_page, Page::Gpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_watcher.result().task.gpuEntry);
        auto *page = window.m_gpuPage;
        QVERIFY(page);
        QCOMPARE(page->selected(), 0);
        QCOMPARE(window.width(), opening.width());
        QCOMPARE(window.height(), std::max(opening.height(), window.minimumHeight()));
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(page->history(0).size(), 1);
        QCOMPARE(page->history(0).last().values[0].value_or(1), 0);
        for (int i : {1, 2})
            fixture.write(u"sys/bus/pci/devices/0000:0%1:00.0/power/runtime_status"_s.arg(i), "active\n");
        QVERIFY(!trace.calls.contains(u"2"_s));
        auto *combo = page->findChild<QComboBox *>();
        const int cpu = window.m_cpuHistory.size(), memory = window.m_memoryHistory.size();
        for (int tick = 1; tick <= 3; ++tick) {
            trace.calls.clear();
            stat(100 + tick);
            now += std::chrono::seconds(2);
            files.hold = true;
            window.refresh();
            QVERIFY(files.started.tryAcquire(1, 2000));
            for (int i = 0; i < 10; ++i)
                combo->setCurrentIndex(1 - i % 2);
            files.resume.release();
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(window.m_cpuHistory.size(), cpu + tick);
            QCOMPARE(window.m_memoryHistory.size(), memory + tick);
            QCOMPARE(page->history(0).size(), 1 + tick); // late same-index result was dropped
            QCOMPARE(page->history(0).last().values[0].value_or(0), 10);
            QVERIFY(page->history(0).last().breakBefore);
            trace.calls.removeDuplicates();
            QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"1"_s, u"meminfo"_s, u"2"_s}));
        }
        trace.calls.clear();
        combo->setCurrentIndex(1);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(page->history(1).size(), 1);
        QCOMPARE(page->history(1).last().values[0].value_or(0), 20);
        trace.calls.removeDuplicates();
        QCOMPARE(trace.calls, QStringList{u"2"_s});

        // A deadline during a card-only read must run without another timer tick.
        trace.calls.clear();
        now += std::chrono::seconds(2);
        stat(104);
        files.hold = true;
        combo->setCurrentIndex(0);
        QVERIFY(files.started.tryAcquire(1, 2000));
        window.refresh();
        files.resume.release();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), cpu + 4);
        QCOMPARE(window.m_memoryHistory.size(), memory + 4);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::GpuHistory);
        QCOMPARE(trace.calls.first(), u"1"_s);
        QVERIFY(trace.calls.indexOf(u"stat"_s) > 0);
        QCOMPARE(trace.calls.last(), u"2"_s);
        combo->setCurrentIndex(1);
        QTRY_VERIFY(!window.m_refreshActive);
        auto *collector = window.m_gpuCollector.get();
        const auto before = files.reads;
        now += std::chrono::seconds(2);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        // This card could sleep. The worker checks status and control only
        // (control is missing here) and reports the break without a point.
        QCOMPARE(files.reads, before + 2);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::GpuHistory);
        window.selectPage(Page::Gpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_gpuCollector.get(), collector);
        QVERIFY(window.m_watcher.result().task.gpuEntry);
        QVERIFY(page->history(1).last().breakBefore);

        fixture.write(u"sys/bus/pci/devices/0000:02:00.0/power/control"_s, "on");
        for (auto target : {Page::Applications, Page::Processes, Page::Cpu, Page::Memory, Page::Network}) {
            const auto points = page->history(1).size();
            const auto cpuPoints = window.m_cpuHistory.size(), memPoints = window.m_memoryHistory.size();
            if (target == Page::Applications)
                window.m_total->setText(u"pending"_s);
            QList<QFuture<Window::Refresh>> tasks;
            const auto started = connect(&window.m_watcher, &QFutureWatcherBase::started, &window,
                                         [&] { tasks.append(window.m_watcher.future()); });
            const auto disconnectTasks = qScopeGuard([&] { disconnect(started); });
            files.hold = true;
            trace.calls.clear();
            now += std::chrono::seconds(2);
            window.selectPage(target);
            QTRY_VERIFY_WITH_TIMEOUT(files.started.available(), 2000);
            QVERIFY(files.started.tryAcquire());
            QVERIFY(window.m_gpuHistoryActive);
            if (target == Page::Applications)
                QVERIFY(window.m_total->text() != u"pending");
            QCOMPARE(window.m_cpuHistory.size(), cpuPoints);
            QCOMPARE(window.m_memoryHistory.size(), memPoints);
            QCOMPARE(trace.calls.last(), u"1"_s);
            window.refresh();
            QVERIFY(window.m_regularSamplePending);
            if (target == Page::Processes) {
                window.refreshProcessesAfterAction();
                QVERIFY(window.m_processKeepPending);
            }
            if (target == Page::Cpu) {
                window.m_hasCoreTemperatureSensors = true;
                window.m_coreReadPending = true;
            }
            files.resume.release();
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(!window.m_regularSamplePending && !window.m_processKeepPending && !window.m_coreReadPending);
            using Kind = Window::SampleKind;
            QList<Kind> expected{Kind::Seed, Kind::GpuHistory};
            if (target == Page::Processes)
                expected << Kind::ProcessKeep;
            if (target == Page::Cpu)
                expected << Kind::CoreTemperatures;
            expected << Kind::Regular << Kind::GpuHistory;
            QList<Kind> actual;
            for (const auto &task : std::as_const(tasks))
                actual << task.result().task.kind;
            QCOMPARE(actual, expected);
            QCOMPARE(page->history(1).size(), points + 2);
            QVERIFY(!page->history(1).last().breakBefore);
            window.selectPage(Page::Gpu);
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(!page->history(1).last().breakBefore);
        }
        files.hold = true;
        now += std::chrono::seconds(2);
        window.selectPage(Page::Memory);
        QTRY_VERIFY_WITH_TIMEOUT(files.started.available(), 2000);
        QVERIFY(files.started.tryAcquire());
        const auto pointCount = page->history(1).size();
        const auto token = window.m_stop.get_token();
        window.selectPage(Page::Gpu);
        QVERIFY(token.stop_requested());
        files.resume.release();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(page->history(1).size(), pointCount + 1);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::GpuHistory);
        for (bool minimize : {false, true}) {
            if (minimize)
                window.showMinimized();
            else
                window.hide();
            QTRY_VERIFY(!window.m_samplingCadence);
            auto count = files.reads;
            window.refresh();
            QCOMPARE(files.reads, count);
            window.showNormal();
            QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
            QVERIFY(files.reads > count);
            QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::GpuHistory);
            QVERIFY(page->history(1).last().breakBefore);
        }
        using Interval = Window::PageInterval;
        QSignalSpy finished(&window.m_watcher, &QFutureWatcherBase::finished);
        for (const auto cadence : {Interval::HalfSecond, Interval::FiveSeconds}) {
            window.setPageInterval(Page::Gpu, cadence);
            QTRY_VERIFY(!window.m_refreshActive);
            const auto timer = window.m_timer->id();
            now += std::chrono::milliseconds(int(cadence));
            combo->setCurrentIndex(1 - combo->currentIndex());
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(window.m_timer->id(), timer);
            QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::GpuOnly);
            QCOMPARE(page->history(page->selected()).last().cadenceMs, int(cadence));
        }

        // Replace an in-flight card-only task with a seed. Missed deadlines
        // during the next regular task coalesce into exactly one catch-up.
        const int count = page->history(0).size();
        files.hold = true;
        combo->setCurrentIndex(0);
        QVERIFY(files.started.tryAcquire(1, 2000));
        window.setPageInterval(Page::Gpu, Interval::HalfSecond);
        files.resume.release();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(page->history(0).size(), count + 1);
        QCOMPARE(page->history(0).last().cadenceMs, 500);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        finished.clear();
        now += std::chrono::milliseconds(500);
        files.hold = true;
        window.refresh();
        QVERIFY(files.started.tryAcquire(1, 2000));
        for (int i = 0; i < 4; ++i)
            window.refresh();
        files.resume.release();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(finished.size(), 3); // Two primary ticks and one batch for the other GPU.
        QCOMPARE(page->history(0).size(), count + 3);

        const auto hover = [&] {
            auto *graph = page->findChild<QWidget *>(u"gpuPlot0"_s);
            QPoint pos(graph->width() - 1, 10);
            QHelpEvent event(QEvent::ToolTip, pos, graph->mapToGlobal(pos));
            QApplication::sendEvent(graph, &event);
            return QToolTip::text();
        };
        auto *usage = page->findChild<QLabel *>(u"gpuUsage"_s);
        for (bool visit : {false, true}) {
            const auto tip = hover();
            QVERIFY(!tip.isEmpty());
            const auto last = page->history(0).last().timeMs;
            const int points = page->history(0).size();
            files.hold = true;
            window.refresh();
            QVERIFY(files.started.tryAcquire(1, 2000));
            window.setPageInterval(Page::Gpu, Interval::Paused);
            QVERIFY(window.m_stop.stop_requested());
            files.resume.release();
            QTRY_VERIFY(!window.m_refreshActive);
            const int reads = files.reads;
            finished.clear();
            combo->setCurrentIndex(1);
            QVERIFY(!window.m_refreshActive);
            QVERIFY(usage->text().contains(u"20"));
            QVERIFY(hover().contains(u"20"));
            window.hide();
            QTRY_VERIFY(!window.windowHandle()->isExposed());
            window.show();
            QTRY_VERIFY(window.windowHandle()->isExposed());
            combo->setCurrentIndex(0);
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_gpuPending);
            QCOMPARE(finished.size(), 1); // Re-exposure seed.
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
            QCOMPARE(window.m_timer->interval(), 2000);
            QCOMPARE(finished.size(), 2);
            QVERIFY(window.m_gpuPending && window.m_watcher.result().task.background);
            finished.clear();
            if (visit) {
                window.selectPage(Page::Memory);
                QTRY_VERIFY(!window.m_refreshActive);
                stat(120);
                window.refresh();
                QTRY_VERIFY(!window.m_refreshActive);
                finished.clear();
                window.selectPage(Page::Gpu);
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(finished.size(), 1);
                finished.clear();
            }
            for (auto type : {QEvent::LanguageChange, QEvent::LocaleChange, QEvent::FontChange, QEvent::PaletteChange}) {
                QEvent event(type);
                QApplication::sendEvent(page, &event);
            }
            QCOMPARE(page->history(0).size(), points);
            QCOMPARE(page->history(0).last().timeMs, last);
            QVERIFY(usage->text().contains(u"10"));
            QCOMPARE(hover(), tip);
            QCOMPARE(files.reads, reads);
            QCOMPARE(finished.size(), 0);
            window.setPageInterval(Page::Gpu, Interval::HalfSecond);
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(finished.size(), 2);
            QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::GpuHistory);
            QCOMPARE(page->history(0).size(), points + 1);
            QVERIFY(page->history(0).last().breakBefore);
            stat(visit ? 130 : 110);
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_cpuHistory.last().p);
            // Hide breaks the first valid shared point, which Memory already supplied on a visit.
            QCOMPARE(window.m_cpuHistory.last().breakBefore, !visit);
            QVERIFY(!window.m_memoryHistory.last().breakBefore); // Background tick consumed the hide gap.
        }

        Window early(fixture.paths);
        early.setPageInterval(Page::Network, Interval::Paused);
        early.m_gpuFiles = &files;
        early.selectPage(Page::Gpu);
        files.hold = true;
        early.show();
        QTRY_VERIFY(early.windowHandle()->isExposed());
        QTRY_VERIFY(files.started.available());
        QVERIFY(files.started.tryAcquire());
        early.setPageInterval(Page::Gpu, Interval::Paused);
        files.resume.release();
        QTRY_VERIFY(!early.m_refreshActive);
        QVERIFY(early.m_machine && !early.m_machineUiPending); // Filled before any device reads.
        QVERIFY(early.m_watcher.result().task.background);
        for (auto *label : early.m_gpuPage->findChildren<QLabel *>())
            QVERIFY(label->isHidden() || label->text() != u"No graphics cards found");
        early.setPageInterval(Page::Gpu, Interval::TwoSeconds);
        QTRY_VERIFY(early.m_machine && !early.m_refreshActive);
        QCOMPARE(early.m_gpuPage->history(0).size(), 1);
        early.setPageInterval(Page::Gpu, Interval::Paused);
        QTRY_VERIFY(!early.m_refreshActive);
        const int frozen = files.reads;
        auto *other = early.m_gpuPage;
        other->findChild<QComboBox *>()->setCurrentIndex(1);
        QVERIFY(!early.m_refreshActive);
        QCOMPARE(files.reads, frozen);
        QCOMPARE(other->findChild<QLabel *>(u"gpuUsage"_s)->text(), u"—"_s);
        QCOMPARE(other->findChild<QLabel *>(u"gpuDriver"_s)->text(), u"amdgpu"_s);
        QVERIFY(other->findChild<QLabel *>(u"gpuStatus"_s)->isHidden());
        QCOMPARE(other->history(1).size(), 1); // Recorded alongside card 0 on resume.
    }

    void intelSources()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using Source = About::IntelSource;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        Window w(fixture.paths);
        stopWhenHidden(w);
        w.m_machine = About::readMachineInfo(fixture.paths);
        w.m_machine->gpus.clear();
        for (const auto &driver : {u"i915"_s, u"xe"_s}) {
            About::GpuInfo card;
            card.driver = driver;
            card.pciAddress = driver == u"xe" ? u"0000:02:00.0"_s : u"0000:01:00.0"_s;
            const auto path = u"sys/bus/pci/devices/"_s + card.pciAddress + u"/"_s;
            fixture.write(path + u"power/runtime_status"_s, "active");
            fixture.write(path + u"drm/card0/dev"_s, "1:3");
            QVERIFY(QFile::link(driver, fixture.paths.path(path + u"driver"_s)));
            w.m_machine->gpus.append(card);
            const auto name = driver == u"xe" ? u"xe"_s : u"intel"_s;
            QVERIFY(QDir().mkpath(fixture.paths.path(u"usr/lib"_s)));
            QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s,
                                fixture.paths.path(u"usr/lib/ksystemstats_"_s + name + u"_helper"_s)));
        }
        w.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *w.m_machine);
        w.m_timer->disconnect(&w);
        qputenv("PTM_TEST_HELPER", "fast");
        const auto cleanup = qScopeGuard([] { qunsetenv("PTM_TEST_HELPER"); });
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive);
        QVERIFY(w.m_gpuSessions[0].helper && w.m_gpuSessions[0].helper->running());
        w.selectPage(Page::Gpu);
        QTRY_VERIFY(w.m_gpuSessions[0].helper && w.m_gpuSessions[0].helper->totals().latest.render.base);
        auto *page = w.m_gpuPage;
        auto *combo = page->findChild<QComboBox *>();
        auto *caption = page->findChild<QLabel *>(u"gpuUsageCaption"_s);
        const auto run = w.m_gpuSessions[0].helper->totals().start;
        w.setPageInterval(Page::Gpu, Interval::FiveSeconds);
        QTRY_VERIFY(!w.m_refreshActive);
        QCOMPARE(w.m_gpuSessions[0].helper->totals().start, run);
        w.refresh();
        settleSamples(w);
        QVERIFY(!page->history(0).isEmpty());
        const auto count = page->history(0).size();
        w.setPageInterval(Page::Gpu, Interval::Paused);
        QVERIFY(!w.m_gpuSessions[0].helper->running());
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        combo->setCurrentIndex(1);
        QCOMPARE(page->choice().source, Source::Apps);
        combo->setCurrentIndex(0);
        QCOMPARE(caption->accessibleName(), u"Usage"_s);
        QCOMPARE(page->history(0).size(), count);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        w.setPageInterval(Page::Gpu, Interval::FiveSeconds);
        QCOMPARE(page->history(0).size(), count);
        QTRY_VERIFY(w.m_gpuSessions[0].helper->running());
        combo->setCurrentIndex(1);
        QTRY_VERIFY(!w.m_refreshActive);
        QVERIFY(w.m_gpuSessions[0].helper->running());
        QVERIFY(!w.m_gpuSessions[1].helper);
        w.setPageInterval(Page::Gpu, Interval::Paused);
        w.setPageInterval(Page::Gpu, Interval::FiveSeconds);
        QTRY_VERIFY(!w.m_refreshActive);
        QVERIFY(w.m_gpuSessions[0].helper->running());
        QVERIFY(!w.m_gpuSessions[1].helper);
        const auto status = u"sys/bus/pci/devices/0000:02:00.0/power/runtime_status"_s;
        fixture.write(status, "suspended");
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        QTRY_VERIFY(!w.m_refreshActive);
        QVERIFY(w.m_gpuSessions[0].helper->running());
        QVERIFY(!w.m_gpuSessions[1].helper);
        fixture.write(status, "active");
        w.refresh();
        QTRY_VERIFY(w.m_gpuSessions[1].helper && w.m_gpuSessions[1].helper->totals().received);
        w.setPageInterval(Page::Gpu, Interval::Paused); // Whole card xe must stop too.
        QVERIFY(!w.m_gpuSessions[1].helper->running());
        w.setPageInterval(Page::Gpu, Interval::FiveSeconds);
        QTRY_VERIFY(w.m_gpuSessions[1].helper && w.m_gpuSessions[1].helper->totals().received);
        w.hide();
        QTRY_VERIFY(!w.m_gpuSessions[1].helper->running());
        w.show();
        QTRY_VERIFY(w.m_gpuSessions[1].helper->running());
        w.showMinimized();
        QTRY_VERIFY(!w.m_gpuSessions[1].helper->running());
        w.showNormal();
        QTRY_VERIFY(w.m_gpuSessions[1].helper->running());
        w.selectPage(Page::Cpu);
        QVERIFY(!w.m_gpuSessions[1].helper->running());
        qputenv("PTM_TEST_HELPER", "error");
        w.selectPage(Page::Gpu);
        QTRY_VERIFY_WITH_TIMEOUT(page->choice().failed && !w.m_refreshActive, 2000);
        QCOMPARE(page->choice().source, Source::Apps);
        QCOMPARE(caption->accessibleName(), u"App usage"_s);
        QVERIFY(page->findChild<QLabel *>(u"gpuUsage"_s)->toolTip().contains(u"stopped working"));
        qputenv("PTM_TEST_HELPER", "fast");
        w.selectPage(Page::Cpu);
        w.selectPage(Page::Gpu);
        QTRY_VERIFY(!w.m_refreshActive);
        QVERIFY(!w.m_gpuSessions[1].helper->running());
        QVERIFY(page->choice().failed);
        w.setPageInterval(Page::Gpu, Interval::Paused);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        QVERIFY(!w.m_gpuSessions[1].helper->running());
        QCOMPARE(caption->accessibleName(), u"App usage"_s);
        w.setPageInterval(Page::Gpu, Interval::FiveSeconds);
        QTRY_VERIFY(w.m_gpuSessions[1].helper->totals().latest.render.base);
        w.refresh();
        QTRY_VERIFY(!w.m_refreshActive);
        QVERIFY(!page->history(1).isEmpty());
        const auto timer = w.m_timer->id();
        const auto cpu = w.m_cpuHistory.size(), memory = w.m_memoryHistory.size();
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        QVERIFY(page->history(1).isEmpty());
        QCOMPARE(caption->accessibleName(), u"App usage"_s);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        QTRY_VERIFY(!w.m_refreshActive && !w.m_gpuPending);
        QVERIFY(!w.m_gpuSessions[1].helper->running());
        QCOMPARE(w.m_timer->id(), timer);
        QCOMPARE(w.m_cpuHistory.size(), cpu);
        QCOMPARE(w.m_memoryHistory.size(), memory);
        combo->setCurrentIndex(0);
        QTRY_VERIFY(w.m_gpuSessions[0].helper->running());
        QCOMPARE(page->choice().source, Source::Whole);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        QTRY_VERIFY(!w.m_refreshActive);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        // The worker may have finished already, but delivery is still
        // queued. The previous request must not start a child on return.
        QVERIFY(w.m_refreshActive);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        QTRY_VERIFY(!w.m_refreshActive);
        QCOMPARE(page->choice().source, Source::Apps);
        QVERIFY(!w.m_gpuSessions[0].helper->running());
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        QTRY_VERIFY(w.m_gpuSessions[0].helper->totals().received);
        const auto nextRun = w.m_gpuSessions[0].helper->totals().start;
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        QCOMPARE(w.m_gpuSessions[0].helper->totals().start, nextRun);
        w.chooseIntel(w.m_gpuStore.selected(), Source::Apps);
        qputenv("PTM_TEST_HELPER", "exit");
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        QTRY_VERIFY_WITH_TIMEOUT(page->choice().failed, 2000);
        qputenv("PTM_TEST_HELPER", "fast");
        w.chooseIntel(w.m_gpuStore.selected(), Source::Whole);
        QTRY_VERIFY(w.m_gpuSessions[0].helper->totals().received);
        QVERIFY(!page->choice().failed);
    }

    void intelMenu_data()
    {
        QTest::addColumn<int>("rail");
        for (int i = 0; i < 3; ++i)
            QTest::newRow(QByteArray::number(i).constData()) << i;
    }

    void intelMenu()
    {
        QFETCH(int, rail);
        using Page = Window::Page;
        using Source = About::IntelSource;
        Fixture fixture;
        Window w(fixture.paths);
        w.show();
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QTRY_VERIFY(!w.m_refreshActive);
        w.setPageInterval(Page::Gpu, Window::PageInterval::Paused);
        w.selectPage(Page::Gpu);
        About::GpuInfo a, b, c;
        a.driver = u"i915"_s;
        b.driver = u"xe"_s;
        c.driver = u"amdgpu"_s;
        w.m_gpuPage->setCards({a,b,c});
        auto *combo = w.m_gpuPage->findChild<QComboBox *>();
        if (rail == 1)
            w.resize(w.minimumWidth() + 300, w.height());
        if (rail)
            w.findChild<QToolButton *>(u"navigationToggle"_s)->click();
        w.openSettingsMenu();
        auto *root = w.m_settingsMenu;
        auto *entry = root->actions()[1];
        QCOMPARE(entry->text(), u"Intel Usage"_s);
        auto *menu = entry->menu();
        auto *whole = menu->actions().first();
        auto *apps = menu->actions().last();
        QVERIFY(whole->isChecked() && whole->isEnabled());
        auto open = [&] {
            w.openSettingsMenu();
            root->setActiveAction(entry);
            QTest::keyClick(root, Qt::Key_Right);
            QTRY_VERIFY(menu->isVisible());
        };
        open();
        QTest::keyClick(menu, Qt::Key_Escape);
        QTRY_VERIFY(!menu->isVisible() && root->isVisible());
        open();
        menu->setActiveAction(apps);
        QTest::keyClick(menu, Qt::Key_Return);
        QCOMPARE(w.m_gpuPage->choice().source, Source::Apps);
        combo->setCurrentIndex(1);
        open();
        QVERIFY(whole->text().contains(u"keeps this GPU awake"));
        QVERIFY(apps->isChecked());
        combo->setCurrentIndex(0);
        whole->trigger();
        QCOMPARE(w.m_gpuPage->choice().source, Source::Apps);
        open();
        QTest::keyClick(menu, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(w.m_page, Page::Cpu);
        whole->trigger();
        QCOMPARE(w.m_gpuPage->choice().source, Source::Apps);
        w.openSettingsMenu();
        QVERIFY(!entry->isVisible());
        root->hide();
        w.selectPage(Page::Gpu);
        combo->setCurrentIndex(2);
        w.openSettingsMenu();
        QVERIFY(!entry->isVisible());
        root->hide();
        combo->setCurrentIndex(0);
        About::GpuSnapshot missing;
        missing.index = 0;
        w.m_gpuPage->apply(missing, 2000);
        open();
        QVERIFY(!whole->isEnabled() && whole->text().contains(u"not installed"));
        QCloseEvent close;
        QSpontaneKeyEvent::setSpontaneous(&close);
        QApplication::instance()->notify(menu->windowHandle(), &close);
        QTRY_VERIFY(!root->isVisible());
        open(); // Teardown while both popups own focus.
    }

    void intelWorker()
    {
        using Page = Window::Page;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        const auto path = u"sys/bus/pci/devices/0000:01:00.0/"_s;
        fixture.write(path + u"power/runtime_status"_s, "active");
        fixture.write(path + u"drm/card0/dev"_s, "1:3");
        QVERIFY(QFile::link(u"i915"_s, fixture.paths.path(path + u"driver"_s)));
        fixture.write(u"proc/42/fdinfo/3"_s, "drm-driver: i915\ndrm-pdev: 0000:01:00.0\ndrm-client-id: 1\ndrm-engine-render: 0 ns\n");
        QVERIFY(QDir().mkpath(fixture.paths.path(u"proc/42/fd"_s)));
        const auto node = fixture.paths.path(u"card0"_s);
        QVERIFY(QFile::link(u"/dev/null"_s, node));
        QVERIFY(QFile::link(node, fixture.paths.path(u"proc/42/fd/3"_s)));
        auto now = 10s;
        auto clock = [&] { return About::CpuSampleTime{now,now}; };
        struct Files final : About::GpuFiles {
            int reads = 0;
            QSemaphore entered, resume;
            int openInfo(int directory, const char *name) override
            {
                if (++reads == 2) {
                    entered.release();
                    resume.tryAcquire(1, 5000);
                }
                return GpuFiles::openInfo(directory, name);
            }
        } files;
        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_machine = About::readMachineInfo(fixture.paths);
        About::GpuInfo card;
        card.driver = u"i915"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        window.m_machine->gpus = {card};
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine, clock);
        window.m_gpuCollector = std::make_unique<About::GpuCollector>(fixture.paths, window.m_machine->gpus, clock, &files);
        window.m_timer->disconnect(&window);
        window.selectPage(Page::Cpu);
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        QCOMPARE(files.reads,0);
        window.selectPage(Page::Gpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(files.reads,1);
        const int cpu = window.m_cpuHistory.size(), memory = window.m_memoryHistory.size();
        now += 2s;
        fixture.write(u"proc/stat"_s,"cpu 200 0 0 200\ncpu0 200 0 0 200\n");
        window.refresh();
        QVERIFY(files.entered.tryAcquire(1, 2000));
        QVERIFY(window.m_refreshActive);
        files.resume.release();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(),cpu + 1);
        QCOMPARE(window.m_memoryHistory.size(),memory + 1);
        QCOMPARE(window.m_gpuPage->history(0).size(),1);
        window.setPageInterval(Page::Gpu, Window::PageInterval::Paused);
        settleSamples(window);
        now += 2s;
        window.refresh();
        settleSamples(window);
        QVERIFY(window.m_watcher.result().task.background);
        QCOMPARE(window.m_cpuHistory.size(), cpu + 2);
        QCOMPARE(window.m_memoryHistory.size(), memory + 2);
        QCOMPARE(window.m_gpuPage->history(0).size(), 1);
        QCOMPARE(files.reads,2);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(files.reads,2);
    }

    void gpuIntervalTransitions_data()
    {
        QTest::addColumn<int>("from");
        for (int from : {500, 1000, 2000, 5000})
            QTest::newRow(QByteArray::number(from).constData()) << from;
    }

    void gpuIntervalTransitions()
    {
        QFETCH(int, from);
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        const auto path = u"sys/bus/pci/devices/0000:01:00.0/"_s;
        fixture.write(path + u"power/runtime_status"_s, "active");
        fixture.write(path + u"gpu_busy_percent"_s, "20");
        fixture.write(path + u"vcn_busy_percent"_s, "0");
        QVERIFY(QDir().mkpath(fixture.paths.path(path + u"drm/card0"_s)));
        QVERIFY(QFile::link(u"amdgpu"_s, fixture.paths.path(path + u"driver"_s)));
        auto time = 10000ms;
        int tick = 100;
        auto advance = [&](int ms) {
            time += std::chrono::milliseconds(ms);
            const auto n = QByteArray::number(++tick);
            const auto counters = n + " 0 0 " + n + "\n";
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        advance(0);
        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_machine = About::readMachineInfo(fixture.paths);
        About::GpuInfo card;
        card.driver = u"amdgpu"_s;
        card.pciAddress = u"0000:01:00.0"_s;
        window.m_machine->gpus = {card};
        auto clock = [&] { return About::CpuSampleTime{time, time}; };
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine, clock);
        window.m_gpuCollector = std::make_unique<About::GpuCollector>(fixture.paths, window.m_machine->gpus, clock);
        window.m_timer->disconnect(&window);
        window.selectPage(Page::Gpu);
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        const auto &history = window.m_gpuPage->history(0);
        QCOMPARE(history.size(), 1);
        constexpr std::array intervals{500, 1000, 2000, 5000};
        for (int to : intervals) {
            if (from == to)
                continue;
            for (int delay : {1, from - 1}) {
                window.setPageInterval(Page::Gpu, Interval(from));
                QTRY_VERIFY(!window.m_refreshActive);
                advance(from);
                window.refresh();
                QTRY_VERIFY(!window.m_refreshActive);
                const int gpu = history.size(), cpu = window.m_cpuHistory.size(), memory = window.m_memoryHistory.size();
                advance(delay);
                window.setPageInterval(Page::Gpu, Interval(to));
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(window.m_timer->interval(), to);
                const bool due = 100 * delay >= 85 * to;
                QCOMPARE(history.size(), gpu + int(due));
                QCOMPARE(history[gpu - 1].cadenceMs, from);
                QCOMPARE(history.last().cadenceMs, due ? to : from);
                QVERIFY(!history.last().breakBefore);
                QCOMPARE(window.m_cpuHistory.size(), cpu);
                QCOMPARE(window.m_memoryHistory.size(), memory);
                advance(to);
                window.refresh();
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(window.m_cpuHistory.size(), cpu + 1);
                QCOMPARE(window.m_memoryHistory.size(), memory + 1);
                QVERIFY(window.m_cpuHistory.last().p && !window.m_cpuHistory.last().breakBefore);
                QVERIFY(!window.m_memoryHistory.last().breakBefore);
                advance(9 * to / 4 + 1);
                window.refresh();
                QTRY_VERIFY(!window.m_refreshActive);
                QVERIFY(history.last().breakBefore);
            }
        }

        // Three low readings start a 6300 ms window. The new seed at
        // +1900 ms must neither end it nor move its deadline.
        if (from != 2000)
            return;
        window.setPageInterval(Page::Gpu, Interval::OneSecond);
        QTRY_VERIFY(!window.m_refreshActive);
        fixture.write(path + u"gpu_busy_percent"_s, "0");
        window.setPageInterval(Page::Gpu, Interval::TwoSeconds);
        QTRY_VERIFY(!window.m_refreshActive);
        auto read = [&](int ms) {
            advance(ms);
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
        };
        read(2000);
        read(2000);
        const int points = history.size();
        advance(1900);
        window.setPageInterval(Page::Gpu, Interval::HalfSecond);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().gpu->state, About::GpuState::Quiet);
        for (int i = 0; i < 8; ++i)
            read(500);
        QCOMPARE(history.size(), points);
        read(500);
        QCOMPARE(history.size(), points + 1);
        QCOMPARE(history.last().cadenceMs, 500);
        QVERIFY(!history.last().breakBefore);
    }

    void networkSamplingAndWatcher()
    {
        using namespace std::chrono_literals;
        namespace N = NetworkTestFixture;
        using Page = Window::Page;
        N::Fixture fixture;
        fixture.file(u"proc/meminfo"_s, "MemTotal: 1048576 kB\nMemAvailable: 600000 kB\n");
        fixture.file(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        fixture.device(u"eth2"_s, 2);
        fixture.device(u"wifi7"_s, 7, "DEVTYPE=wlan");
        fixture.device(u"eth8"_s, 8);
        fixture.device(u"wifi9"_s, 9, "DEVTYPE=wlan", ARPHRD_ETHER, u"pci"_s, 0);
        fixture.file(u"sys/devices/pci/8/power/runtime_status"_s, "suspended\n");
        fixture.v4 = {N::route(2, 1), N::route(7, 10)};

        NetworkReadTrace trace;
        for (auto [name, inode] : {std::pair{u"proc/stat"_s, &trace.stat},
                                  std::pair{u"proc/meminfo"_s, &trace.meminfo}}) {
            struct stat info{};
            QCOMPARE(::stat(QFile::encodeName(fixture.paths.path(name)).constData(), &info), 0);
            *inode = info.st_ino;
        }
        networkReadTrace = &trace;
        const auto clearTrace = qScopeGuard([] { networkReadTrace = nullptr; });

        Window window(fixture.paths);
        stopWhenHidden(window);
        window.m_timer->disconnect(&window);
        N::FakeTransport *route = nullptr, *generic = nullptr;
        int inventories = 0, addressDumps = 0, routeDumps = 0;
        int watchersOpened = 0, watchersClosed = 0, watcherDrains = 0;
        NetworkEventTransport *events = nullptr;
        std::chrono::nanoseconds time = std::chrono::milliseconds(About::cpuHistoryTimeMs());
        std::chrono::nanoseconds offset = 0ns;
        bool fail = false, holdCounter = false;
        QSemaphore counterStarted, releaseCounter;
        window.m_makeNetworkCollector = [&] {
            auto routeSocket = N::Fixture::make(route);
            auto wifiSocket = N::Fixture::make(generic);
            route->respond = [&](const N::Sent &sent) {
                switch (sent.header.nlmsg_type) {
                case RTM_GETLINK:
                    if (sent.dump()) {
                        ++inventories;
                        route->dump(sent, fixture.links);
                    } else {
                        const auto idx = N::decode<ifinfomsg>(sent.body).ifi_index;
                        trace.calls << QString::number(idx);
                        if (holdCounter && idx == 2) {
                            counterStarted.release();
                            if (!releaseCounter.tryAcquire(1, 5000))
                                return;
                        }
                        if (!fail || idx != 2)
                            route->reply(sent, N::counter(idx, fixture.rx, fixture.tx));
                    }
                    break;
                case RTM_GETADDR:
                    ++addressDumps;
                    route->dump(sent, fixture.addresses);
                    break;
                case RTM_GETROUTE:
                    ++routeDumps;
                    route->dump(sent, N::decode<rtmsg>(sent.body).rtm_family == AF_INET ? fixture.v4 : fixture.v6);
                    break;
                default: QFAIL("Unexpected route request");
                }
            };
            generic->respond = [&](const N::Sent &sent) {
                trace.calls << u"wifi"_s;
                if (sent.header.nlmsg_type == GENL_ID_CTRL)
                    generic->reply(sent, N::genl(GENL_ID_CTRL, CTRL_CMD_NEWFAMILY, N::attr(CTRL_ATTR_FAMILY_ID, N::Family)));
                else if (sent.command() == NL80211_CMD_GET_INTERFACE)
                    generic->reply(sent, fixture.wifi);
                else
                    generic->dump(sent, fixture.stations);
            };
            return std::make_unique<About::NetworkCollector>(fixture.paths, std::move(routeSocket),
                std::move(wifiSocket), [&] { return time + offset; });
        };
        window.m_makeNetworkWatcher = [&] {
            auto socket = std::make_unique<NetworkEventTransport>(watchersOpened, watchersClosed, watcherDrains);
            events = socket.get();
            return std::make_unique<About::NetworkWatcher>(std::move(socket));
        };
        // Keep injected dependencies alive until all worker reads have ended.
        const auto stop = qScopeGuard([&] {
            window.hide();
            window.m_stop.request_stop();
            window.m_watcher.waitForFinished();
        });

        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
            [&] { return About::CpuSampleTime{time, time + offset}; });
        const auto countersOnly = [&] {
            auto calls = trace.calls;
            calls.removeAll(u"stat"_s);
            calls.removeAll(u"meminfo"_s);
            return calls;
        };
        int cycles = 0;
        const auto advance = [&](std::chrono::milliseconds cadence = 2s) {
            time += cadence;
            fixture.rx += 2000;
            fixture.tx += 500;
            const auto busy = QByteArray::number(110 + ++cycles * 10);
            const auto idle = QByteArray::number(140 + cycles * 90);
            fixture.file(u"proc/stat"_s, "cpu " + busy + " 0 0 " + idle + "\ncpu0 " + busy + " 0 0 " + idle + "\n");
        };
        const auto tick = [&](std::chrono::milliseconds cadence = 2s) {
            advance(cadence);
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
        };

        for (const auto page : {Page::Applications, Page::Cpu, Page::Memory}) {
            window.selectPage(page);
            QTRY_VERIFY(!window.m_refreshActive);
            trace.calls.clear();
            tick();
            QCOMPARE(countersOnly(), (QStringList{u"2"_s, u"7"_s}));
            QVERIFY(route && generic && window.m_networkWatcher);
        }
        QVERIFY(!window.m_networkPage);
        const auto appWalks = window.steadyStateCounters().memoryReadRequests;
        const auto cpuPoints = window.m_cpuHistory.size();
        const auto memoryPoints = window.m_memoryHistory.size();

        trace.calls.clear();
        window.selectPage(Page::Network);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"2"_s, u"7"_s, u"meminfo"_s}));
        QCOMPARE(inventories, 1);
        QCOMPARE(watchersOpened, 1);
        QVERIFY(window.m_networkWatcher && window.m_networkNotifier);
        auto *page = window.m_networkPage;
        QCOMPARE(page->selectedIfindex(), 2);
        QCOMPARE(page->inventory().adapters.size(), 4);
        QCOMPARE(page->series(2)->history.size(), 3);
        QCOMPARE(page->series(2)->rates->receiveBps, 8000.);
        QVERIFY(page->findChild<QLabel *>("networkReceive")->text() != u"—"_s);
        QCOMPARE(window.m_cpuHistory.size(), cpuPoints);
        QCOMPARE(window.m_memoryHistory.size(), memoryPoints);
        trace.calls.clear();
        tick();
        QCOMPARE(countersOnly(), (QStringList{u"2"_s, u"7"_s}));
        QCOMPARE(page->series(2)->history.size(), 4);
        QCOMPARE(page->series(7)->history.size(), 4);
        QCOMPARE(window.m_cpuHistory.size(), cpuPoints + 1);
        QCOMPARE(window.m_memoryHistory.size(), memoryPoints + 1);
        QVERIFY(!window.m_cpuHistory.last().breakBefore && !window.m_memoryHistory.last().breakBefore);
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, appWalks);

        page->selectAdapter(7);
        trace.calls.clear();
        tick();
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"2"_s, u"7"_s, u"meminfo"_s, u"wifi"_s, u"wifi"_s, u"wifi"_s}));
        page->selectAdapter(9);
        trace.calls.clear();
        tick();
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"2"_s, u"7"_s, u"meminfo"_s}));
        page->selectAdapter(7);

        const auto queued = [&](N::Reply reply) {
            events->post(reply);
            QTRY_VERIFY(window.m_networkResyncPending);
        };
        fixture.device(u"eth3"_s, 3);
        queued(N::link(3));
        events->post(N::link(3));
        QCoreApplication::processEvents();
        QCOMPARE(inventories, 1);
        tick();
        QCOMPARE(inventories, 2);
        QVERIFY(watcherDrains >= 1);
        QVERIFY(page->series(3) && page->series(3)->history.isEmpty());
        QCOMPARE(page->selectedIfindex(), 7);
        tick();
        QCOMPARE(page->series(3)->history.size(), 1);

        // A replacement with a new ifindex cannot inherit the old history.
        fixture.remove(u"wifi7"_s, 7);
        fixture.device(u"wifi10"_s, 10, "DEVTYPE=wlan");
        auto gone = N::link(7);
        gone.type = RTM_DELLINK;
        events->post(gone);
        queued(N::link(10));
        tick();
        QCOMPARE(inventories, 3);
        QCOMPARE(page->selectedIfindex(), 2);
        QVERIFY(!page->series(7));
        QVERIFY(page->series(10) && page->series(10)->history.isEmpty());

        fail = true;
        const int points = page->series(2)->history.size();
        tick();
        QCOMPARE(page->series(2)->history.size(), points);
        QVERIFY(!page->series(2)->rates);
        fail = false;
        tick();
        QCOMPARE(page->series(2)->history.size(), points);
        tick();
        QVERIFY(page->series(2)->history.last().breakBefore);

        const int kept = page->series(2)->history.size();
        const int beforeCancelCpu = window.m_cpuHistory.size();
        const int beforeCancelMemory = window.m_memoryHistory.size();
        advance();
        holdCounter = true;
        window.refresh();
        {
            const auto release = qScopeGuard([&] { releaseCounter.release(); });
            QVERIFY(counterStarted.tryAcquire(1, 2000));
            window.selectPage(Page::Cpu);
            holdCounter = false; // The replacement history task must not stall.
        }
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), beforeCancelCpu);
        QCOMPARE(window.m_memoryHistory.size(), beforeCancelMemory);
        // The cancelled page read is replaced by the due history task.
        QCOMPARE(page->series(2)->history.size(), kept + 1);
        QVERIFY(window.m_networkWatcher && window.m_networkNotifier);
        QCOMPARE(watchersClosed, 0);
        trace.calls.clear();
        tick();
        QCOMPARE(countersOnly(), (QStringList{u"2"_s, u"3"_s, u"10"_s}));
        QVERIFY(!window.m_cpuHistory.last().breakBefore && !window.m_memoryHistory.last().breakBefore);
        window.selectPage(Page::Network);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(inventories, 3);
        QCOMPARE(watchersOpened, 1);
        QCOMPARE(page->series(2)->history.size(), kept + 2);
        QVERIFY(page->findChild<QLabel *>("networkReceive")->text() != u"—"_s);
        tick();
        QCOMPARE(page->series(2)->history.size(), kept + 3);
        QVERIFY(!page->series(2)->history.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore && !window.m_memoryHistory.last().breakBefore);

        const auto reopen = [&] {
            window.showNormal();
            QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive && window.m_networkWatcher);
        };
        window.hide();
        QVERIFY(!window.m_networkWatcher && !window.m_networkNotifier);
        QCOMPARE(watchersClosed, 1);
        trace.calls.clear();
        tick();
        QVERIFY(trace.calls.isEmpty());
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        reopen();
        QCOMPARE(inventories, 4);
        tick();
        QVERIFY(page->series(2)->history.last().breakBefore);
        QVERIFY(window.m_cpuHistory.last().breakBefore && window.m_memoryHistory.last().breakBefore);

        window.showMinimized();
        QTRY_VERIFY(!window.m_networkWatcher && !window.m_networkNotifier);
        QCOMPARE(watchersClosed, 2);
        QCoreApplication::processEvents();
        reopen();
        QCOMPARE(inventories, 5);
        tick();
        QVERIFY(page->series(2)->history.last().breakBefore);
        QVERIFY(window.m_cpuHistory.last().breakBefore && window.m_memoryHistory.last().breakBefore);

        const auto beforeSuspend = page->series(2)->history.size();
        offset += 300ms;
        tick();
        QVERIFY(window.m_memoryHistory.last().breakBefore);
        QCOMPARE(page->series(2)->history.size(), beforeSuspend);
        QVERIFY(!page->series(2)->rates);
        tick();
        QVERIFY(page->series(2)->history.last().breakBefore);
        QVERIFY(window.m_cpuHistory.last().breakBefore);

        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        time += 121s;
        window.selectPage(Page::Network);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(page->findChild<QLabel *>("networkGraphScale")->text(), u"100 Kbps"_s);
        QVERIFY(page->series(2)->history.size() > 0);
        tick();
        QCOMPARE(page->series(2)->history.size(), 1);
        QVERIFY(page->series(2)->history.last().breakBefore);
        using Interval = Window::PageInterval;
        fixture.wifi = N::wifiInterface(10, NL80211_IFTYPE_STATION, "Example Lab", {});
        fixture.stations = {N::wifiStation(10, N::attr(NL80211_STA_INFO_SIGNAL, qint8(-60)))};
        page->selectAdapter(10);
        page->setLocale(QLocale::c());
        trace.calls.clear();
        const auto inventoryReads = [&] { return std::array{inventories, addressDumps, routeDumps}; };
        const auto reads = inventoryReads();
        fixture.field(u"eth2"_s, u"speed"_s, "1000");
        const auto cpuBeforeChange = window.m_cpuHistory.size();
        const auto memoryBeforeChange = window.m_memoryHistory.size();
        advance(1700ms);
        window.setPageInterval(Page::Network, Interval::HalfSecond);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 500);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QCOMPARE(window.m_cpuHistory.size(), cpuBeforeChange);
        QCOMPARE(window.m_memoryHistory.size(), memoryBeforeChange);
        QCOMPARE(page->series(2)->history.size(), 2);
        QCOMPARE(inventoryReads(), reads);
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"2"_s, u"3"_s, u"10"_s, u"meminfo"_s, u"wifi"_s, u"wifi"_s}));

        for (int count : {3, 4}) {
            trace.calls.clear();
            tick(500ms);
            QCOMPARE(page->series(2)->history.size(), count);
            QCOMPARE(page->series(2)->history.last().cadenceMs, 500);
            QVERIFY(!page->series(2)->history.last().breakBefore);
            QCOMPARE(page->series(2)->rates->receiveBps, 32000.);
            QVERIFY(window.m_cpuHistory.last().p && !window.m_cpuHistory.last().breakBefore);
            QCOMPARE(window.m_cpuHistory.last().cadenceMs, 500);
            QCOMPARE(window.m_memoryHistory.last().cadenceMs, 500);
            QVERIFY(!window.m_memoryHistory.last().breakBefore);
            QCOMPARE(inventoryReads(), reads);
            QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"2"_s, u"3"_s, u"10"_s, u"meminfo"_s, u"wifi"_s, u"wifi"_s}));
        }

        const auto label = [page](const char *name) {
            return page->findChild<QLabel *>(QString::fromLatin1(name));
        };
        auto *graph = page->findChild<QWidget *>(u"networkGraph"_s);
        const auto hover = [graph] {
            const QPoint pos(graph->width() - 1, graph->height() / 2);
            QHelpEvent help(QEvent::ToolTip, pos, graph->mapToGlobal(pos));
            QApplication::sendEvent(graph, &help);
            return QToolTip::isVisible() ? QToolTip::text() : QString();
        };
        QCOMPARE(label("networkName")->text(), u"Example Lab"_s);
        const auto wifiRate = label("networkReceive")->text();
        const auto wifiTotal = label("networkReceived")->text();
        const auto totalTip = label("networkReceived")->toolTip();
        const auto graphTip = hover();
        QVERIFY(graphTip.contains(u"0.0 s ago") && graphTip.contains(u"32 Kbps"));
        const auto pointsBeforePause = page->series(10)->history.size();
        const auto graphScale = label("networkGraphScale")->text();
        const auto cpuBeforePause = window.m_cpuHistory.size();
        const auto memoryBeforePause = window.m_memoryHistory.size();
        const auto drainsBeforePause = watcherDrains;
        const auto closedBeforePause = watchersClosed;
        const auto openedBeforePause = watchersOpened;
        advance(500ms);
        holdCounter = true;
        window.refresh();
        {
            const auto release = qScopeGuard([&] { releaseCounter.release(); });
            QVERIFY(counterStarted.tryAcquire(1, 2000));
            window.setPageInterval(Page::Network, Interval::Paused);
            QVERIFY(window.m_stop.stop_requested());
            QVERIFY(!window.m_networkWatcher && !window.m_networkNotifier);
        }
        QTRY_VERIFY(!window.m_refreshActive);
        holdCounter = false;
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QVERIFY(!window.m_resetUsageOnNextSample && !window.m_resetPowerOnNextSample);
        QVERIFY(!window.m_usageBreakPending && !window.m_memoryResumeBreak);
        QCOMPARE(watchersClosed, closedBeforePause + 1);
        QCOMPARE(window.m_cpuHistory.size(), cpuBeforePause);
        QCOMPARE(window.m_memoryHistory.size(), memoryBeforePause);
        QCOMPARE(page->series(10)->history.size(), pointsBeforePause);
        QCOMPARE(label("networkReceive")->text(), wifiRate);
        QCOMPARE(label("networkReceived")->text(), wifiTotal);
        QCOMPARE(label("networkReceived")->toolTip(), totalTip);
        QCOMPARE(label("networkGraphScale")->text(), graphScale);
        QCOMPARE(hover(), graphTip);

        QSignalSpy finished(&window.m_watcher, &QFutureWatcherBase::finished);
        trace.calls.clear();
        QTest::qWait(550);
        tick(); // Shared stat and meminfo only.
        QCOMPARE(label("networkReceive")->text(), wifiRate);
        QCOMPARE(hover(), graphTip);
        page->selectAdapter(2);
        QCOMPARE(label("networkLink")->text(), u"2.5 Gbps"_s);
        QCOMPARE(label("networkReceive")->text(), u"32 Kbps"_s);
        QVERIFY(hover().contains(u"0.0 s ago"));
        page->selectAdapter(10);
        QCOMPARE(label("networkName")->text(), u"Example Lab"_s);
        QCOMPARE(label("networkReceived")->text(), wifiTotal);
        QCOMPARE(hover(), graphTip);

        class Translator final : public QTranslator
        {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *source, const char *, int) const override
            {
                if (qstrcmp(source, "Receive") == 0)
                    return u"Download"_s;
                return {};
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto removeTranslator = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        QTRY_COMPARE(label("networkReceiveCaption")->text(), u"Download"_s);
        page->selectAdapter(2);
        page->setLocale(QLocale(QLocale::German, QLocale::Germany));
        QCOMPARE(label("networkLink")->text(), u"2,5 Gbps"_s);
        QVERIFY(hover().contains(u"0,0 s ago"));
        auto font = page->font();
        font.setPixelSize(QFontMetrics(font).height() + 2);
        page->setFont(font);
        auto palette = page->palette();
        palette.setColor(QPalette::Mid, Qt::green);
        page->setPalette(palette);
        QCoreApplication::processEvents();
        QCOMPARE(label("networkLink")->text(), u"2,5 Gbps"_s);
        QVERIFY(hover().contains(u"0,0 s ago"));
        page->setFont({});
        page->setPalette({});
        page->setLocale(QLocale::c());
        page->selectAdapter(10);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(inventoryReads(), reads);
        QCOMPARE(watcherDrains, drainsBeforePause);
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"meminfo"_s}));

        for (const auto other : {Page::Applications, Page::Cpu, Page::Memory}) {
            window.selectPage(other);
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(window.m_timer->interval(), 2000);
            tick();
            QVERIFY(countersOnly().isEmpty());
            QVERIFY(!window.m_networkWatcher && !window.m_networkNotifier);
        }
        trace.calls.clear();
        finished.clear();
        window.selectPage(Page::Network);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(window.pageInterval(Page::Network), Interval::Paused);
        QCOMPARE(label("networkReceive")->text(), wifiRate);
        QCOMPARE(label("networkReceived")->text(), wifiTotal);
        QCOMPARE(label("networkReceived")->toolTip(), totalTip);
        QCOMPARE(page->series(10)->history.size(), pointsBeforePause);
        QCOMPARE(hover(), graphTip);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"meminfo"_s}));

        // Only Network owes a break after visiting other pages.
        // There is no suspend or counter anomaly to break Network for us.
        const auto networkPoints = page->series(2)->history.size();
        window.setPageInterval(Page::Network, Interval::HalfSecond);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(watchersOpened, openedBeforePause + 1);
        QVERIFY(window.m_networkWatcher && window.m_networkNotifier);
        QCOMPARE(inventoryReads(), (std::array{reads[0] + 1, reads[1] + 1, reads[2] + 1}));
        QCOMPARE(page->series(2)->history.size(), networkPoints);
        page->selectAdapter(2);
        QCOMPARE(label("networkLink")->text(), u"1.0 Gbps"_s);
        tick(500ms);
        QCOMPARE(page->series(2)->history.size(), networkPoints + 1);
        QVERIFY(page->series(2)->history.last().breakBefore);
        QVERIFY(window.m_cpuHistory.last().p && !window.m_cpuHistory.last().breakBefore);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        tick(500ms);
        QVERIFY(!page->series(2)->history.last().breakBefore);

        // A short pause cannot rely on a timeout to break the Network line.
        // Withhold the resume seed, then replace it. Only acceptance clears the debt.
        window.setPageInterval(Page::Network, Interval::Paused);
        settleSamples(window);
        advance(1ms);
        window.setPageInterval(Page::Network, Interval::HalfSecond);
        window.m_watcher.waitForFinished();
        window.setPageInterval(Page::Network, Interval::OneSecond);
        QVERIFY(window.m_networkPauseBreak);
        settleSamples(window);
        QVERIFY(!window.m_networkPauseBreak);
        tick(1s);
        QVERIFY(page->series(2)->history.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore && !window.m_memoryHistory.last().breakBefore);
        window.setPageInterval(Page::Network, Interval::HalfSecond);
        settleSamples(window);
        tick(500ms);
        QVERIFY(!page->series(2)->history.last().breakBefore);
        window.setPageInterval(Page::Network, Interval::Paused);
        QTRY_VERIFY(!window.m_refreshActive);
        const auto frozen = hover();
        QVERIFY(frozen.contains(u"0.0 s ago"));
        trace.calls.clear();
        finished.clear();
        window.hide();
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        window.showNormal();
        QTRY_VERIFY(window.windowHandle()->isExposed());
        QTRY_VERIFY(!window.m_refreshActive);
        window.showMinimized();
        QTRY_VERIFY(window.isMinimized());
        QCoreApplication::processEvents(); // Deliver the pending minimize before restoring.
        QVERIFY(!window.recording() && !window.m_timer->isActive());
        offset += 121s;
        window.showNormal();
        QTRY_VERIFY(!window.isMinimized() && window.windowHandle()->isExposed());
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_background && window.m_timer->isActive() && !window.m_networkWatcher && !window.m_networkNotifier);
        QCOMPARE(finished.size(), 2);
        QCOMPARE(trace.calls, (QStringList{u"stat"_s, u"meminfo"_s, u"stat"_s, u"meminfo"_s}));
        QCOMPARE(hover(), frozen);

        window.setPageInterval(Page::Network, Interval::HalfSecond);
        QTRY_VERIFY(!window.m_refreshActive);
        tick(500ms);
        QCOMPARE(page->series(2)->history.size(), 1);
        QVERIFY(page->series(2)->history.last().breakBefore);

        // Keep the page detached through inventory changes, even on retranslation.
        window.selectPage(Page::Memory);
        settleSamples(window);
        QEvent language(QEvent::LanguageChange);
        QApplication::sendEvent(page, &language);
        const auto oldName = label("networkName")->text();
        trace.calls.clear();
        fixture.field(u"eth2"_s, u"carrier"_s, "0");
        queued(N::link(2));
        tick();
        QVERIFY(!page->series(2)->rates);
        fixture.field(u"eth2"_s, u"carrier"_s, "1");
        queued(N::link(2));
        tick();
        QVERIFY(!page->series(2)->rates);
        tick();
        QVERIFY(page->series(2)->history.last().breakBefore);
        fixture.rx = 0;
        tick();
        QVERIFY(!page->series(2)->rates);
        tick();
        QVERIFY(page->series(2)->history.last().breakBefore);
        fixture.remove(u"wifi10"_s, 10);
        queued(N::link(10));
        tick();
        QVERIFY(!page->series(10));
        fixture.device(u"wifi11"_s, 10, "DEVTYPE=wlan");
        queued(N::link(10));
        tick();
        QVERIFY(page->series(10) && page->series(10)->history.isEmpty());
        QCOMPARE(label("networkName")->text(), oldName);
        QVERIFY(!trace.calls.contains(u"wifi"_s));
        window.selectPage(Page::Network);
        settleSamples(window);
        QVERIFY(page->series(10)->history.isEmpty());
    }

    void networkIntervalPreferences()
    {
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        constexpr std::array pages{Page::Cpu, Page::Memory, Page::Network, Page::Gpu};
        constexpr std::array choices{Interval::HalfSecond, Interval::Paused, Interval::OneSecond,
                                     Interval::FiveSeconds, Interval::TwoSeconds};
        Fixture fixture;
        const auto noCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        const auto noWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        Window window(fixture.paths);
        stopWhenHidden(window);
        window.m_makeNetworkCollector = noCollector;
        window.m_makeNetworkWatcher = noWatcher;
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);

        for (const auto page : pages) {
            window.selectPage(page);
            for (const auto choice : choices) {
                window.setPageInterval(page, choice);
                QTRY_VERIFY(!window.m_refreshActive);
                for (const auto other : pages)
                    QCOMPARE(window.pageInterval(other), other == page ? choice : Interval::TwoSeconds);
                QVERIFY(window.m_timer->isActive());
                QCOMPARE(window.m_background, choice == Interval::Paused);
                if (choice != Interval::Paused)
                    QCOMPARE(window.m_timer->interval(), int(choice));
            }
        }

        // Visit all running pages in every order from each paused page.
        for (const auto paused : pages) {
            auto order = pages;
            do {
                window.selectPage(paused);
                QTRY_VERIFY(!window.m_refreshActive);
                window.setPageInterval(paused, Interval::Paused);
                for (const auto page : order) {
                    window.selectPage(page);
                    QTRY_VERIFY(!window.m_refreshActive);
                    QVERIFY(window.m_timer->isActive());
                    QCOMPARE(window.m_background, page == paused);
                    QCOMPARE(window.m_timer->interval(), 2000);
                }
                window.selectPage(paused);
                QVERIFY(!window.m_samplingCadence);
                window.setPageInterval(paused, Interval::TwoSeconds);
                QTRY_VERIFY(!window.m_refreshActive);
            } while (std::next_permutation(order.begin(), order.end()));
        }

        for (const auto page : pages)
            window.setPageInterval(page, Interval::Paused);
        for (const auto page : pages) {
            window.selectPage(page);
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
            QCOMPARE(window.m_timer->interval(), 2000);
            window.hide();
            QTRY_VERIFY(!window.windowHandle()->isExposed());
            window.showNormal();
            QTRY_VERIFY(window.windowHandle()->isExposed());
            window.showMinimized();
            QTRY_VERIFY(window.isMinimized());
            window.showNormal();
            QTRY_VERIFY(!window.isMinimized() && window.windowHandle()->isExposed());
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
            QCOMPARE(window.m_timer->interval(), 2000);
        }

        window.selectPage(Page::Applications);
        window.setPageInterval(Page::Applications, Interval::Paused);
        QCOMPARE(window.pageInterval(Page::Applications), Interval::TwoSeconds);
        QVERIFY(window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        for (const auto page : pages)
            QCOMPARE(window.pageInterval(page), Interval::Paused);

        Window fresh(fixture.paths);
        for (const auto page : pages)
            QCOMPARE(fresh.pageInterval(page), Interval::TwoSeconds);
    }

    void memoryNavigation_data()
    {
        QTest::addColumn<bool>("memoryFirst");
        QTest::newRow("memory-first") << true;
        QTest::newRow("cpu-first") << false;
    }

    void memoryNavigation()
    {
        QFETCH(bool, memoryFirst);
        using Window = About::AboutWindow;
        using Page = Window::Page;
        Fixture fixture;
        fixture.app(u"editor"_s, 100, "Editor");
        fixture.pss(100, 214);
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1048576 kB\nMemAvailable: 600000 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        QVERIFY(!window.m_cpuPage && !window.m_memoryPage);
        QCOMPARE(window.m_pages->count(), 1);
        QCOMPARE(window.m_apps->model()->rowCount(), 2);
        QVERIFY(window.m_memoryHistory.isEmpty());
        const int width = window.minimumWidth();
        const auto oldAvailable = window.m_available->text();
        const auto requests = window.steadyStateCounters().memoryReadRequests;
        const auto press = [&](Page page) { QTest::keyClick(&window, Qt::Key_1 + int(page), Qt::ControlModifier); };

        if (memoryFirst) {
            press(Page::Memory);
            QVERIFY(!window.m_cpuPage);
            QCOMPARE(window.m_pages->currentWidget(), static_cast<QWidget *>(window.m_memoryPage));
            press(Page::Cpu);
        } else {
            press(Page::Cpu);
            QVERIFY(!window.m_memoryPage);
            QCOMPARE(window.m_pages->currentWidget(), static_cast<QWidget *>(window.m_cpuPage));
            press(Page::Memory);
        }
        QCOMPARE(window.m_pages->count(), 3);
        QCOMPARE(window.m_pages->widget(1)->objectName(), memoryFirst ? u"memoryPage"_s : u"cpuPage"_s);
        for (const auto page : {Page::Memory, Page::Cpu, Page::Memory}) {
            press(page);
            QCOMPARE(window.m_page, page);
            QCOMPARE(window.m_pages->currentWidget()->objectName(), page == Page::Memory ? u"memoryPage"_s : u"cpuPage"_s);
            QTRY_VERIFY(!window.m_refreshActive);
        }
        QCOMPARE(window.minimumWidth(), width);
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, requests);
        QCOMPARE(window.m_available->text(), oldAvailable);

        fixture.write(u"proc/meminfo"_s, "MemTotal: 1048576 kB\nMemAvailable: 300000 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 110 0 0 190\ncpu0 110 0 0 190\n");
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);
        QVERIFY(window.m_cpuHistory.last().p);
        QCOMPARE(window.m_memoryHistory.last().inUseKib, 748576);
        QCOMPARE(window.m_available->text(), oldAvailable);
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, requests);

        press(Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().task.pssMode, About::MemoryCollector::PssMode::Refresh);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, requests + 1);
        QCOMPARE(window.m_memoryHistory.size(), 1);
        QVERIFY(window.m_available->text() != oldAvailable);
    }

    void memoryCadenceAndStops()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::CpuInterval;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemFree: 350 kB\nMemAvailable: 1100 kB\n");
        int ticks = 0;
        const auto stat = [&] {
            ++ticks;
            const auto counters = QByteArray::number(ticks) + " 0 0 " + QByteArray::number(10 * ticks) + "\n";
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat();
        Window window(fixture.paths);
        stopWhenHidden(window);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        const auto tick = [&] {
            window.m_timer->stop(); // Drive individual regular ticks.
            const int count = window.m_memoryHistory.size();
            stat();
            window.refresh();
            QTRY_COMPARE(window.m_memoryHistory.size(), count + 1);
            QVERIFY(window.m_cpuHistory.last().p);
        };
        tick();
        QCOMPARE(window.m_memoryHistory.last().inUseKib, 650);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 2000);
        window.setCpuInterval(Interval::HalfSecond);
        window.selectPage(Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 500);
        QCOMPARE(window.m_memoryHistory.size(), 1);
        tick();
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 500);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(window.m_memoryHistory.size(), 2);
        tick();
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 2000);

        window.selectPage(Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        window.setCpuInterval(Interval::Paused);
        QVERIFY(!window.m_samplingCadence);
        QVERIFY(!window.m_resetUsageOnNextSample && !window.m_resetPowerOnNextSample);
        QVERIFY(!window.m_usageBreakPending && !window.m_memoryResumeBreak);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(window.m_memoryHistory.size(), 3);
        tick();
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        window.selectPage(Page::Cpu);
        QCOMPARE(window.m_cpuInterval, Interval::Paused);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QVERIFY(window.m_cpuPage->isVisible());
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        tick();
        QVERIFY(!window.m_memoryHistory.last().breakBefore);

        for (const bool minimize : {false, true}) {
            if (minimize)
                window.showMinimized();
            else
                window.hide();
            QTRY_VERIFY(!window.m_samplingCadence);
            QVERIFY(window.m_memoryResumeBreak && window.m_usageBreakPending);
            window.showNormal();
            QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
            tick();
            QVERIFY(window.m_memoryHistory.last().breakBefore);
            QVERIFY(window.m_cpuHistory.last().breakBefore);
        }
    }

    // The window installs the label tooltip filter for the whole app and
    // removes it with itself (#349): a plain-toolTip label shows its tip
    // only over its text while a window exists, anywhere once it's gone.
    void labelTooltipFilterInstalled()
    {
        QLabel probe(u"3.20 GHz"_s);
        probe.setToolTip(u"tip"_s);
        probe.resize(400, 20);
        probe.show();
        const auto area = About::labelTextArea(&probe);
        const QPoint gap(390, 10);
        QVERIFY(!area.contains(gap));
        const auto hover = [&](QPoint pos) {
            QToolTip::hideText();
            if (!QTest::qWaitFor([] { return !QToolTip::isVisible(); }))
                return true;
            QHelpEvent help(QEvent::ToolTip, pos, probe.mapToGlobal(pos));
            QApplication::sendEvent(&probe, &help);
            return QToolTip::isVisible();
        };
        {
            Fixture fixture;
            About::AboutWindow window(fixture.paths);
            QVERIFY(!hover(gap));
            QVERIFY(hover(area.center()));
            QCOMPARE(QToolTip::text(), u"tip"_s);
        }
        QVERIFY(hover(gap));
        QToolTip::hideText();
    }

    void memoryHistoryGapBoundaries()
    {
        using namespace std::chrono_literals;
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        const auto append = [&](auto monotonic, auto boottime, auto cadence) {
            window.appendMemoryPoint({{monotonic, boottime}, 1000, 400}, cadence);
        };
        append(0ms, 1s, 500ms);
        QCOMPARE(window.m_memoryHistory.last().timeMs, 1000);
        append(750ms, 1750ms, 500ms);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        append(1501ms, 2501ms, 500ms);
        QVERIFY(window.m_memoryHistory.last().breakBefore);
        append(1801ms, 2802ms, 500ms);
        QVERIFY(window.m_memoryHistory.last().breakBefore); // 1 ms suspended.
        append(3801ms, 4802ms, 2s);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
    }

    void memoryHistoryAcrossPageSwitch_data()
    {
        QTest::addColumn<int>("sourcePage");
        QTest::addColumn<int>("targetPage");
        QTest::addColumn<int>("cadenceMs");
        QTest::addColumn<int>("beforeSwitchMs");
        QTest::addColumn<bool>("suspended");
        QTest::newRow("applications-to-cpu-2s") << 0 << 2 << 2000 << 1700 << false;
        QTest::newRow("applications-to-cpu-500ms") << 0 << 2 << 500 << 1700 << false;
        QTest::newRow("applications-to-cpu-1s") << 0 << 2 << 1000 << 1700 << false;
        QTest::newRow("applications-to-cpu-5s") << 0 << 2 << 5000 << 1700 << false;
        QTest::newRow("memory-to-cpu") << 3 << 2 << 2000 << 1700 << false;
        QTest::newRow("suspend-across-seed") << 0 << 2 << 500 << 100 << true;
        QTest::newRow("applications-to-memory-500ms") << 0 << 3 << 500 << 1700 << false;
        QTest::newRow("applications-to-memory-1s") << 0 << 3 << 1000 << 1700 << false;
        QTest::newRow("applications-to-memory-2s") << 0 << 3 << 2000 << 1700 << false;
        QTest::newRow("applications-to-memory-5s") << 0 << 3 << 5000 << 1700 << false;
        QTest::newRow("cpu-to-memory-500ms") << 2 << 3 << 500 << 1700 << false;
        QTest::newRow("cpu-to-memory-5s") << 2 << 3 << 5000 << 1700 << false;
        QTest::newRow("suspend-across-memory-seed") << 0 << 3 << 500 << 100 << true;
        QTest::newRow("applications-to-network-500ms") << 0 << 5 << 500 << 1700 << false;
        QTest::newRow("cpu-to-network-1s") << 2 << 5 << 1000 << 1700 << false;
        QTest::newRow("memory-to-network-2s") << 3 << 5 << 2000 << 1700 << false;
        QTest::newRow("applications-to-network-5s") << 0 << 5 << 5000 << 1700 << false;
        QTest::newRow("network-to-cpu-500ms") << 5 << 2 << 500 << 1700 << false;
        QTest::newRow("network-to-memory-1s") << 5 << 3 << 1000 << 1700 << false;
        QTest::newRow("suspend-across-network-seed") << 0 << 5 << 500 << 100 << true;
        QTest::newRow("applications-to-disk-2s") << 0 << 4 << 2000 << 1700 << false;
        QTest::newRow("disk-to-memory-500ms") << 4 << 3 << 500 << 1700 << false;
        QTest::newRow("suspend-across-disk-seed") << 0 << 4 << 500 << 100 << true;
    }

    void memoryHistoryAcrossPageSwitch()
    {
        QFETCH(int, sourcePage);
        QFETCH(int, targetPage);
        QFETCH(int, cadenceMs);
        QFETCH(int, beforeSwitchMs);
        QFETCH(bool, suspended);
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        About::CpuSampleTime now{8s, 10s};
        Window window(fixture.paths);
        window.m_machine = About::readMachineInfo(fixture.paths);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
                                                                     [&now] { return now; });
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        const auto target = static_cast<Page>(targetPage);
        window.setPageInterval(target, Window::PageInterval(cadenceMs));
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        window.m_timer->stop();
        if (sourcePage != 0) {
            window.selectPage(static_cast<Page>(sourcePage));
            window.m_timer->stop();
            QTRY_VERIFY(!window.m_refreshActive);
        }

        now.monotonic += 2s;
        now.boottime += 2s;
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);

        const std::chrono::milliseconds beforeSwitch(beforeSwitchMs);
        const std::chrono::milliseconds cadence(cadenceMs);
        now.monotonic += beforeSwitch;
        now.boottime += beforeSwitch + (suspended ? 1ms : 0ms);
        window.selectPage(target);
        window.m_timer->stop();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QCOMPARE(window.m_memoryHistory.size(), 1);
        QCOMPARE(window.m_memoryResumeBreak, suspended);

        for (int count : {2, 3}) {
            now.monotonic += cadence;
            now.boottime += cadence;
            window.refresh();
            QTRY_COMPARE(window.m_memoryHistory.size(), count);
            QCOMPARE(window.m_memoryHistory.last().cadenceMs, cadenceMs);
            QCOMPARE(window.m_memoryHistory.last().inUseKib, 600);
            QCOMPARE(window.m_memoryHistory.last().breakBefore, suspended && count == 2);
        }
    }

    void memoryIconFallback()
    {
        Fixture fixture;
        const auto oldName = QIcon::themeName();
        const auto oldSearch = QIcon::themeSearchPaths();
        const auto oldFallback = QIcon::fallbackThemeName();
        const auto oldFallbackSearch = QIcon::fallbackSearchPaths();
        const auto restore = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearch);
            QIcon::setFallbackSearchPaths(oldFallbackSearch);
            QIcon::setFallbackThemeName(oldFallback);
            QIcon::setThemeName(oldName);
        });
        QIcon::setThemeSearchPaths({fixture.dir.path()});
        QIcon::setFallbackThemeName(u"fixture-missing"_s);
        QIcon::setFallbackSearchPaths({});
        const QStringList chain{u"dialog-memory"_s, u"memory"_s, u"computer"_s};
        for (int i = 0; i < 4; ++i) {
            const auto name = u"fixture-icon-%1"_s.arg(i);
            fixture.write(name + u"/index.theme"_s, "[Icon Theme]\nName=Fixture\nDirectories=apps\n\n"
                         "[apps]\nSize=16\nType=Fixed\nContext=Applications\n");
            QVERIFY(QDir().mkpath(fixture.dir.filePath(name + u"/apps"_s)));
            for (int j = i; j < chain.size(); ++j) {
                QImage image(16, 16, QImage::Format_ARGB32);
                image.fill(QColor::fromHsv(j * 120, 255, 255));
                QVERIFY(image.save(fixture.dir.filePath(name + u"/apps/"_s + chain[j] + u".png"_s)));
            }
            QIcon::setThemeName(name);
            About::AboutWindow window(fixture.paths);
            const auto icon = window.findChild<QListWidget *>()->item(3)->icon();
            QVERIFY(!icon.isNull());
            if (i < chain.size()) {
                QCOMPARE(icon.name(), chain[i]);
                QCOMPARE(icon.pixmap(16, 16).toImage().pixelColor(8, 8).rgb(), QColor::fromHsv(i * 120, 255, 255).rgb());
            }
        }
    }

    void selectedRailIcons()
    {
        Fixture fixture;
        const auto oldName = QIcon::themeName();
        const auto oldSearch = QIcon::themeSearchPaths();
        const auto restore = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearch);
            QIcon::setThemeName(oldName);
        });
        const auto theme = u"fixture-rail-icons"_s;
        fixture.write(theme + u"/index.theme"_s, "[Icon Theme]\nName=Rail\nDirectories=apps\n\n"
                      "[apps]\nSize=16\nType=Fixed\nContext=Applications\n");
        QVERIFY(QDir().mkpath(fixture.dir.filePath(theme + u"/apps"_s)));
        const QStringList names{u"view-list-icons"_s, u"view-list-details"_s, u"show-gpu-effects"_s, u"dialog-memory"_s, u"drive-harddisk"_s, u"network-wired"_s, u"monitor"_s};
        for (const auto &name : names) {
            QImage image(16, 16, QImage::Format_ARGB32);
            image.fill(QColor(32, 64, 96));
            QVERIFY(image.save(fixture.dir.filePath(theme + u"/apps/"_s + name + u".png"_s)));
        }
        QIcon::setThemeSearchPaths({fixture.dir.path()});
        QIcon::setThemeName(theme);
        About::AboutWindow window(fixture.paths);
        auto *rail = window.findChild<QListWidget *>();
        QVERIFY(rail);
        for (int row = 0; row < rail->count(); ++row) {
            rail->setCurrentRow(row);
            const auto *item = rail->currentItem();
            QVERIFY(item->isSelected());
            const auto original = QIcon::fromTheme(names[row]);
            const auto size = rail->iconSize();
            const auto normal = original.pixmap(size, QIcon::Normal).toImage();
            const auto selected = original.pixmap(size, QIcon::Selected).toImage();
            QVERIFY(!normal.isNull());
            QVERIFY(normal != selected);
            const auto icon = item->icon();
            QCOMPARE(icon.pixmap(size, QIcon::Normal).toImage(), normal);
            QCOMPARE(icon.pixmap(size, QIcon::Selected).toImage(), normal);
        }
    }

    void railProcessAndAppIcons()
    {
        Fixture fixture;
        const auto oldName = QIcon::themeName();
        const auto oldSearch = QIcon::themeSearchPaths();
        const auto oldFallback = QIcon::fallbackThemeName();
        const auto oldFallbackSearch = QIcon::fallbackSearchPaths();
        const auto restore = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearch);
            QIcon::setFallbackSearchPaths(oldFallbackSearch);
            QIcon::setFallbackThemeName(oldFallback);
            QIcon::setThemeName(oldName);
        });

        // 1. Applications and Processes icons must differ in Breeze (name and rendered pixmap).
        for (const auto &theme : {u"breeze"_s, u"breeze-dark"_s}) {
            if (!QFileInfo::exists(u"/usr/share/icons/"_s + theme + u"/index.theme"_s))
                continue;
            QIcon::setThemeSearchPaths({u"/usr/share/icons"_s});
            QIcon::setFallbackThemeName({});
            QIcon::setFallbackSearchPaths({});
            QIcon::setThemeName(theme);
            About::AboutWindow window(fixture.paths);
            auto *rail = window.findChild<QListWidget *>();
            QVERIFY(rail);
            const auto size = rail->iconSize();
            const auto apps = rail->item(0)->icon();
            const auto procs = rail->item(1)->icon();
            QVERIFY(!apps.isNull());
            QVERIFY(!procs.isNull());
            QVERIFY(apps.name() != procs.name());
            const auto appsImage = apps.pixmap(size, QIcon::Normal).toImage();
            const auto procsImage = procs.pixmap(size, QIcon::Normal).toImage();
            QVERIFY(!appsImage.isNull() && !procsImage.isNull());
            QVERIFY(appsImage != procsImage);
            QList<QImage> railImages;
            for (int row = 0; row < rail->count(); ++row) {
                const auto img = rail->item(row)->icon().pixmap(size, QIcon::Normal).toImage();
                QVERIFY(!img.isNull());
                for (const auto &other : railImages)
                    QVERIFY(img != other);
                railImages.append(img);
            }
        }

        // Adwaita can use the generic computer for both CPU and Memory.
        for (const auto &theme : {u"Papirus"_s, u"Adwaita"_s}) {
            if (!QFileInfo::exists(u"/usr/share/icons/"_s + theme + u"/index.theme"_s))
                continue;
            QIcon::setThemeSearchPaths({u"/usr/share/icons"_s});
            QIcon::setFallbackThemeName({});
            QIcon::setFallbackSearchPaths({});
            QIcon::setThemeName(theme);
            About::AboutWindow window(fixture.paths);
            auto *rail = window.findChild<QListWidget *>();
            QVERIFY(rail);
            for (int row = 0; row < rail->count(); ++row) {
                const auto icon = rail->item(row)->icon();
                QVERIFY(!icon.pixmap(rail->iconSize(), QIcon::Selected).isNull());
            }
            const auto gpu = rail->item(6)->icon().name();
            QVERIFY(gpu.isEmpty() || gpu == u"monitor" || gpu == u"video-display");
        }

        // 2. Fallback chains when primary icons are missing.
        QIcon::setThemeSearchPaths({fixture.dir.path()});
        QIcon::setFallbackThemeName(u"fixture-missing"_s);
        QIcon::setFallbackSearchPaths({});
        const auto saveIcon = [&](const QString &theme, const QString &name, QColor color) {
            QVERIFY(QDir().mkpath(fixture.dir.filePath(theme + u"/apps"_s)));
            QImage image(16, 16, QImage::Format_ARGB32);
            image.fill(color);
            QVERIFY(image.save(fixture.dir.filePath(theme + u"/apps/"_s + name + u".png"_s)));
        };
        const QList<std::pair<int, QStringList>> chains{
            {0, {u"view-list-icons"_s, u"applications-other"_s}},
            {1, {u"view-list-details"_s, u"system-run"_s}},
            {2, {u"show-gpu-effects"_s, u"cpu-symbolic"_s, u"cpu"_s, u"computer"_s}},
            {4, {u"drive-harddisk"_s}},
            {6, {u"monitor"_s, u"video-display"_s}},
        };
        for (const auto &[row, chain] : chains) {
            for (int i = 0; i <= chain.size(); ++i) {
                const auto theme = u"fixture-chain-%1-%2"_s.arg(row).arg(i);
                fixture.write(theme + u"/index.theme"_s, "[Icon Theme]\nName=Chain\nDirectories=apps\n\n"
                              "[apps]\nSize=16\nType=Fixed\nContext=Applications\n");
                for (int j = i; j < chain.size(); ++j)
                    saveIcon(theme, chain[j], QColor::fromHsv(j * 90, 255, 255));
                QIcon::setThemeName(theme);
                About::AboutWindow window(fixture.paths);
                const auto icon = window.findChild<QListWidget *>()->item(row)->icon();
                QVERIFY(!icon.isNull());
                if (i < chain.size()) {
                    QCOMPARE(icon.name(), chain[i]);
                } else {
                    QVERIFY(icon.name().isEmpty());
                    QVERIFY(!icon.pixmap(16, 16).isNull());
                }
            }
        }

        // 3. Lazy fallback: fallback icons must not be looked up when all primaries exist.
        const auto fallbackTheme = u"fixture-lazy-fallback"_s;
        fixture.write(fallbackTheme + u"/index.theme"_s, "[Icon Theme]\nName=Fallback\nDirectories=apps\n\n"
                      "[apps]\nSize=16\nType=Fixed\nContext=Applications\n");
        const QStringList fallbacks{u"sidebar-collapse"_s, u"applications-other"_s, u"system-run"_s,
                                    u"cpu-symbolic"_s, u"cpu"_s, u"computer"_s, u"memory"_s, u"network-workgroup"_s, u"video-display"_s, u"settings-configure"_s};
        for (const auto &name : fallbacks)
            saveIcon(fallbackTheme, name, Qt::red);
        const auto primaryTheme = u"fixture-lazy-primary"_s;
        fixture.write(primaryTheme + u"/index.theme"_s, "[Icon Theme]\nName=Primary\nInherits=fixture-lazy-fallback\nDirectories=apps\n\n"
                      "[apps]\nSize=16\nType=Fixed\nContext=Applications\n");
        const QStringList primaries{u"application-menu"_s, u"view-list-icons"_s, u"view-list-details"_s,
                                    u"show-gpu-effects"_s, u"dialog-memory"_s, u"drive-harddisk"_s, u"network-wired"_s, u"monitor"_s, u"configure"_s,
                                    u"application-x-executable"_s};
        for (const auto &name : primaries)
            saveIcon(primaryTheme, name, Qt::blue);

        const int monitor = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(monitor >= 0);
        const auto closeMonitor = qScopeGuard([&] { ::close(monitor); });
        const auto fallbackIndex = fixture.dir.filePath(fallbackTheme + u"/index.theme"_s);
        QVERIFY(::inotify_add_watch(monitor, QFile::encodeName(fallbackIndex).constData(), IN_OPEN) >= 0);

        char events[4096];
        QIcon::setThemeName(primaryTheme);
        // Evict any fallback names cached by earlier tests from Qt's icon cache (default maxCost 100).
        for (int i = 0; i < 128; ++i)
            QIcon::fromTheme(u"__ptm_evict_%1"_s.arg(i));
        while (::read(monitor, events, sizeof(events)) > 0) {}
        {
            About::AboutWindow window(fixture.paths);
            auto *rail = window.findChild<QListWidget *>();
            QCOMPARE(rail->item(0)->icon().name(), u"view-list-icons"_s);
            QCOMPARE(rail->item(1)->icon().name(), u"view-list-details"_s);
            QCOMPARE(rail->item(4)->icon().name(), u"drive-harddisk"_s);
            QCOMPARE(rail->item(5)->icon().name(), u"network-wired"_s);
            QCOMPARE(rail->item(2)->icon().name(), u"show-gpu-effects"_s);
            QCOMPARE(rail->item(6)->icon().name(), u"monitor"_s);
        }
        QCOMPARE(::read(monitor, events, sizeof(events)), -1);
        QCOMPARE(errno, EAGAIN);
        // Any eager QIcon::fromTheme(fallback) populates Qt's icon cache with an
        // older serial number than a QIcon created right after AboutWindow.
        const qint64 watermark = QIcon(QPixmap(1, 1)).cacheKey();
        for (const auto &name : fallbacks) {
            const auto icon = QIcon::fromTheme(name);
            QVERIFY2(icon.cacheKey() > watermark, qPrintable(name + u" was looked up eagerly"_s));
        }
        while (::read(monitor, events, sizeof(events)) > 0) {}

        // Positive control: removing a primary icon must consult the inherited fallback theme.
        const auto missingTheme = u"fixture-lazy-missing"_s;
        fixture.write(missingTheme + u"/index.theme"_s, "[Icon Theme]\nName=Missing\nInherits=fixture-lazy-fallback\nDirectories=apps\n\n"
                      "[apps]\nSize=16\nType=Fixed\nContext=Applications\n");
        for (const auto &name : primaries) {
            if (name != u"view-list-details"_s)
                saveIcon(missingTheme, name, Qt::blue);
        }
        QIcon::setThemeName(missingTheme);
        {
            About::AboutWindow window(fixture.paths);
            QCOMPARE(window.findChild<QListWidget *>()->item(1)->icon().name(), u"system-run"_s);
        }
        QVERIFY(::read(monitor, events, sizeof(events)) > 0);
        const qint64 afterMissing = QIcon(QPixmap(1, 1)).cacheKey();
        QVERIFY(QIcon::fromTheme(u"system-run"_s).cacheKey() < afterMissing);
    }

    void memoryMenuRoundTrip_data()
    {
        QTest::addColumn<int>("railState");
        QTest::newRow("folded") << 0;
        QTest::newRow("docked") << 1;
        QTest::newRow("floating") << 2;
    }

    void memoryMenuRoundTrip()
    {
        QFETCH(int, railState);
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::CpuInterval;
        Fixture fixture;
        Window window(fixture.paths);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        const auto toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        if (railState == 1) {
            window.resize(window.minimumWidth() + 300, window.height());
            toggle->click();
        }
        window.selectPage(Page::Cpu);
        window.setCpuInterval(Interval::OneSecond);
        for (const bool child : {false, true}) {
            if (railState == 2)
                toggle->click();
            window.openSettingsMenu();
            auto *root = window.m_settingsMenu;
            QTRY_VERIFY(root->isVisible());
            auto *entry = root->actions().first();
            auto *submenu = entry->menu();
            QVERIFY(entry->isVisible());
            if (child) {
                root->setActiveAction(entry);
                QTest::keyClick(root, Qt::Key_Right);
                QTRY_VERIFY(submenu->isVisible());
            }
            QTest::keyClick(child ? submenu : root, Qt::Key_4, Qt::ControlModifier);
            QCOMPARE(window.m_page, Page::Memory);
            QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
            QVERIFY(!window.m_overlay->isVisible());
            submenu->actions().last()->trigger();
            QCOMPARE(window.m_cpuInterval, Interval::OneSecond);
            QCOMPARE(window.m_memoryInterval, Interval::Inherit);
            QCOMPARE(window.m_timer->interval(), 2000);
            if (railState == 2)
                toggle->click();
            window.openSettingsMenu();
            QTRY_VERIFY(root->isVisible());
            QVERIFY(entry->isVisible());
            QVERIFY(root->actions()[1]->isVisible() && root->actions()[1]->isSeparator());
            QCOMPARE(submenu->actions()[0]->isChecked(), true);
            if (child) {
                root->setActiveAction(entry);
                QTest::keyClick(root, Qt::Key_Right);
                QTRY_VERIFY(submenu->isVisible());
            }
            QTest::keyClick(child ? submenu : root, Qt::Key_3, Qt::ControlModifier);
            QCOMPARE(window.m_page, Page::Cpu);
            QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
            QVERIFY(!window.m_overlay->isVisible());
            submenu->actions().last()->trigger();
            QCOMPARE(window.m_cpuInterval, Interval::OneSecond);
            QCOMPARE(window.m_memoryInterval, Interval::Inherit);
            QCOMPARE(window.m_timer->interval(), 1000);
        }
    }

    void memoryIntervalPreferences()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        Fixture fixture;
        fixture.app(u"editor"_s, 100, "Editor");
        fixture.pss(100, 256);
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1048576 kB\nMemAvailable: 524288 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");

        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        QCOMPARE(window.m_cpuInterval, Interval::Inherit);
        QCOMPARE(window.m_memoryInterval, Interval::Inherit);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);

        const std::array all{Interval::Paused, Interval::HalfSecond, Interval::OneSecond,
                             Interval::TwoSeconds, Interval::FiveSeconds};
        for (const auto cpuChoice : all) {
            window.setCpuInterval(cpuChoice);
            for (const auto memChoice : all) {
                window.setMemoryInterval(memChoice);
                QCOMPARE(window.m_cpuInterval, cpuChoice);
                QCOMPARE(window.m_memoryInterval, memChoice);

                window.selectPage(Page::Cpu);
                QTRY_VERIFY(!window.m_refreshActive);
                if (cpuChoice == Interval::Paused) {
                    QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
                    QCOMPARE(window.m_timer->interval(), 2000);
                } else {
                    QCOMPARE(window.m_samplingCadence->count(), int(cpuChoice));
                    QCOMPARE(window.m_timer->interval(), int(cpuChoice));
                }

                window.selectPage(Page::Memory);
                QTRY_VERIFY(!window.m_refreshActive);
                if (memChoice == Interval::Paused) {
                    QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
                    QCOMPARE(window.m_timer->interval(), 2000);
                } else {
                    QCOMPARE(window.m_samplingCadence->count(), int(memChoice));
                    QCOMPARE(window.m_timer->interval(), int(memChoice));
                }

                window.selectPage(Page::Applications);
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(window.m_samplingCadence->count(), 2000);
                QCOMPARE(window.m_timer->interval(), 2000);
                QCOMPARE(window.m_watcher.result().task.pssMode, About::MemoryCollector::PssMode::Refresh);
                window.refresh();
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(window.m_watcher.result().task.pssMode, About::MemoryCollector::PssMode::Scheduled);
            }
        }

        Window fresh(fixture.paths);
        fresh.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        QCOMPARE(fresh.m_cpuInterval, Interval::Inherit);
        QCOMPARE(fresh.m_memoryInterval, Interval::Inherit);
    }

    void memoryPausedBehavior()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono_literals;
        const QLocale previousLocale;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale::c());

        Fixture fixture;
        fixture.write(u"proc/meminfo"_s,
            "MemTotal:       8388608 kB\n"
            "MemFree:        2097152 kB\n"
            "MemAvailable:   4194304 kB\n"
            "Buffers:         524288 kB\n"
            "Cached:         1048576 kB\n"
            "Dirty:           131072 kB\n"
            "Writeback:            0 kB\n"
            "KReclaimable:    262144 kB\n"
            "SReclaimable:    262144 kB\n"
            "SUnreclaim:      131072 kB\n"
            "Committed_AS:   2097152 kB\n"
            "CommitLimit:    4194304 kB\n"
            "SwapTotal:      1048576 kB\n"
            "SwapFree:        524288 kB\n");
        fixture.write(u"proc/swaps"_s,
            "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n"
            "/dev/nvme0n1p2\t\t\tpartition\t1048576\t\t524288\t\t10\n");
        fixture.write(u"proc/pressure/memory"_s,
            "some avg10=1.50 avg60=1.00 avg300=0.50 total=0\n"
            "full avg10=0.25 avg60=0.10 avg300=0.05 total=0\n");
        fixture.write(u"proc/sys/vm/overcommit_memory"_s, "0\n");
        fixture.write(u"sys/class/hwmon/hwmon0/name"_s, "spd5118\n");
        fixture.write(u"sys/class/hwmon/hwmon0/temp1_input"_s, "36000\n");
        int ticks = 0;
        const auto stat = [&] {
            ++ticks;
            const auto counters = QByteArray::number(10 * ticks) + " 0 0 " + QByteArray::number(10 * ticks) + '\n';
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat();

        About::CpuSampleTime now{8s, 10s};
        std::atomic_int dimmReads = 0;
        std::atomic_int dimmMilliDegrees = 36000;
        std::atomic_bool dimmFail = false;

        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        window.m_machine = About::readMachineInfo(fixture.paths);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
                                                                     [&now] { return now; });
        window.m_memoryCollector = std::make_unique<About::MemoryPageCollector>(
            *window.m_memoryReaders,
            [](const About::SystemPaths &) { return About::MemoryProperties{}; },
            [&now] { return now.boottime; },
            [&](const QString &) -> About::MemoryPageCollector::DimmReading {
                ++dimmReads;
                if (dimmFail.load())
                    return {std::nullopt, EIO};
                return {dimmMilliDegrees.load(), 0};
            });
        window.setLocale(QLocale::c());
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(!window.m_refreshActive);

        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 1);
        now.monotonic += 2s;
        now.boottime += 2s;
        stat();
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);
        QCOMPARE(dimmReads.load(), 1);

        auto *graph = window.m_memoryPage->findChild<QWidget *>(u"memoryGraph"_s);
        auto *bar = window.m_memoryPage->findChild<QWidget *>(u"memoryCompositionBar"_s);
        auto *inUse = window.m_memoryPage->findChild<QLabel *>(u"memoryInUse"_s);
        auto *available = window.m_memoryPage->findChild<QLabel *>(u"memoryAvailable"_s);
        auto *pressure = window.m_memoryPage->findChild<QLabel *>(u"memoryPressure"_s);
        auto *dimm = window.m_memoryPage->findChild<QLabel *>(u"memoryDimmTemperature"_s);
        auto *swap = window.m_memoryPage->findChild<QLabel *>(u"memorySwap"_s);
        QVERIFY(graph && bar && inUse && available && pressure && dimm && swap);

        const auto hover = [](QWidget *widget, QPoint pos = {}) {
            if (pos.isNull())
                pos = textCenter(widget);
            QToolTip::hideText();
            QHelpEvent help(QEvent::ToolTip, pos, widget->mapToGlobal(pos));
            QApplication::sendEvent(widget, &help);
            return QToolTip::text();
        };

        QCOMPARE(inUse->text(), u"4.0 GB (0 MB)"_s);
        QCOMPARE(available->text(), u"4.0 GB"_s);
        QCOMPARE(pressure->text(), u"1.5%"_s);
        QCOMPARE(dimm->text(), u"36 °C"_s);
        const QString frozenGraphDesc = graph->accessibleDescription();
        const QString frozenBarDesc = bar->accessibleDescription();
        const QString frozenInUseTip = hover(inUse);
        QVERIFY(frozenInUseTip.contains(u"4194304 KiB"_s));

        // Pause Memory: mutate underlying files and advance clock past 10 s.
        QSignalSpy finished(&window.m_watcher, &QFutureWatcherBase::finished);
        window.setMemoryInterval(Interval::Paused);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QVERIFY(!window.m_resetUsageOnNextSample && !window.m_resetPowerOnNextSample);
        QVERIFY(!window.m_usageBreakPending && !window.m_memoryResumeBreak);
        QVERIFY(window.m_memoryReopenPending);

        fixture.write(u"proc/meminfo"_s,
            "MemTotal:       8388608 kB\n"
            "MemFree:        1048576 kB\n"
            "MemAvailable:   2097152 kB\n"
            "Buffers:         262144 kB\n"
            "Cached:          524288 kB\n"
            "Dirty:            65536 kB\n"
            "Writeback:            0 kB\n"
            "KReclaimable:    131072 kB\n"
            "SReclaimable:    131072 kB\n"
            "SUnreclaim:       65536 kB\n"
            "Committed_AS:   3145728 kB\n"
            "CommitLimit:    4194304 kB\n"
            "SwapTotal:      1048576 kB\n"
            "SwapFree:        262144 kB\n");
        dimmMilliDegrees = 42000;
        for (int i = 0; i < 6; ++i) {
            now.monotonic += 2s;
            now.boottime += 2s;
            stat();
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_watcher.result().task.background);
        }
        QCOMPARE(window.m_memoryHistory.size(), 7);
        QCOMPARE(finished.size(), 7); // Seed plus six shared ticks.
        finished.clear();
        QCOMPARE(dimmReads.load(), 1);
        QCOMPARE(inUse->text(), u"4.0 GB (0 MB)"_s);
        QCOMPARE(available->text(), u"4.0 GB"_s);
        QCOMPARE(dimm->text(), u"36 °C"_s);
        QCOMPARE(graph->accessibleDescription(), frozenGraphDesc);
        QCOMPARE(bar->accessibleDescription(), frozenBarDesc);

        // Hover works on frozen graph, bar, and detail labels.
        QVERIFY(hover(graph, {graph->width() - 1, graph->height() / 2}).contains(u"4.0 GB"_s));
        QVERIFY(hover(bar, {bar->width() / 8, bar->height() / 2}).contains(u"In use: 4.0 GB"_s));
        QVERIFY(hover(dimm).contains(u"36.00 °C"_s));

        // Language and locale changes reformat frozen text with zero worker/DIMM work.
        class Translator final : public QTranslator
        {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *source, const char *, int) const override
            {
                if (qstrcmp(source, "%1 of %2") == 0)
                    return u"%1 out of %2"_s;
                if (qstrcmp(source, "In use") == 0)
                    return u"Active memory"_s;
                return {};
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto removeTranslator = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        QTRY_COMPARE(swap->text(), u"512.0 MB out of 1.0 GB"_s);
        QVERIFY(bar->accessibleDescription().contains(u"Active memory: 4.0 GB"_s));
        window.m_memoryPage->setLocale(QLocale(QLocale::German, QLocale::Germany));
        QCOMPARE(inUse->text(), u"4,0 GB (0 MB)"_s);
        QCOMPARE(pressure->text(), u"1,5%"_s);
        QVERIFY(hover(graph, {graph->width() - 1, graph->height() / 2}).contains(u"4,0 GB"_s));
        QVERIFY(hover(dimm).contains(u"36,00 °C"_s));
        QCOMPARE(finished.size(), 0);
        QCOMPARE(dimmReads.load(), 1);
        window.m_memoryPage->setLocale(QLocale::c());
        QVERIFY(QCoreApplication::removeTranslator(&translator));
        QTRY_COMPARE(swap->text(), u"512.0 MB of 1.0 GB"_s);
        QCOMPARE(inUse->text(), u"4.0 GB (0 MB)"_s);

        // Visit Applications and CPU while Memory is Paused: both histories fill, 0 DIMM reads.
        window.selectPage(Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        now.monotonic += 2s;
        now.boottime += 2s;
        stat();
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 8);
        QCOMPARE(window.m_memoryHistory.last().inUseKib, 6291456);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        QCOMPARE(dimmReads.load(), 1);

        window.selectPage(Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        now.monotonic += 2s;
        now.boottime += 2s;
        stat();
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 9);
        QCOMPARE(dimmReads.load(), 1);

        // Return to Memory while still Paused: frozen details, graph updated via showHistoryThrough().
        const int finishedBeforeReturn = finished.size();
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(finished.size(), finishedBeforeReturn + 1);
        QCOMPARE(dimmReads.load(), 1);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(inUse->text(), u"4.0 GB (0 MB)"_s);
        QCOMPARE(available->text(), u"4.0 GB"_s);
        QCOMPARE(dimm->text(), u"36 °C"_s);
        QVERIFY(graph->accessibleDescription().contains(u"Current 6.0 GB"_s));
        QVERIFY(graph->accessibleDescription().contains(u"minimum 4.0 GB"_s));

        // Resume reopens Memory and updates details without a shared history break.
        window.setMemoryInterval(Interval::OneSecond);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QVERIFY(window.m_watcher.result().task.reopenMemory);
        QCOMPARE(dimmReads.load(), 2);
        QCOMPARE(inUse->text(), u"6.0 GB (0 MB)"_s);
        QCOMPARE(dimm->text(), u"42 °C"_s);
        QCOMPARE(window.m_memoryHistory.size(), 9);

        now.monotonic += 1s;
        now.boottime += 1s;
        stat();
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 10);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 1000);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        QCOMPARE(dimmReads.load(), 2); // Still within 10 s of resume read.

        // Back-off recovery on resume from Memory Paused (reopen() clears 3 consecutive failures).
        dimmFail = true;
        for (int attempt = 0; attempt < 3; ++attempt) {
            now.monotonic += 10s;
            now.boottime += 10s;
            stat();
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
        }
        QCOMPARE(dimmReads.load(), 5);
        QCOMPARE(dimm->text(), u"Unavailable"_s);
        // Fourth 10 s interval while running stays backed off.
        dimmFail = false;
        dimmMilliDegrees = 39000;
        now.monotonic += 10s;
        now.boottime += 10s;
        stat();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 5);
        QCOMPARE(dimm->text(), u"Unavailable"_s);
        // Pause and resume on Memory (after >= 10 s): reopen() re-arms the sensor promptly.
        window.setMemoryInterval(Interval::Paused);
        QTRY_VERIFY(!window.m_refreshActive);
        now.monotonic += 10s;
        now.boottime += 10s;
        window.setMemoryInterval(Interval::TwoSeconds);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_watcher.result().task.reopenMemory);
        QCOMPARE(dimmReads.load(), 6);
        QCOMPARE(dimm->text(), u"39 °C"_s);
    }

    void memoryCrossPageAndStops()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        int ticks = 0;
        const auto stat = [&] {
            ++ticks;
            const auto counters = QByteArray::number(10 * ticks) + " 0 0 " + QByteArray::number(10 * ticks) + '\n';
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat();
        About::CpuSampleTime now{8s, 10s};
        Window window(fixture.paths);
        stopWhenHidden(window);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        window.m_machine = About::readMachineInfo(fixture.paths);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
                                                                     [&now] { return now; });
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);

        const auto tick = [&](std::chrono::milliseconds step) {
            const int before = window.m_memoryHistory.size();
            now.monotonic += step;
            now.boottime += step;
            stat();
            window.refresh();
            QTRY_COMPARE(window.m_memoryHistory.size(), before + 1);
            QVERIFY(window.m_cpuHistory.last().p);
        };

        // 1. CPU Paused + Memory running at 0.5 s in every switch order.
        window.setCpuInterval(Interval::Paused);
        window.setMemoryInterval(Interval::HalfSecond);
        window.selectPage(Page::Cpu);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 500);
        tick(500ms);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 500);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        window.selectPage(Page::Cpu);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        window.selectPage(Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);
        tick(2000ms);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);

        // 2. Memory Paused + CPU running at 1 s in every switch order.
        window.setCpuInterval(Interval::OneSecond);
        window.setMemoryInterval(Interval::Paused);
        window.selectPage(Page::Memory);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        window.selectPage(Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 1000);
        tick(1000ms);
        QCOMPARE(window.m_cpuHistory.last().cadenceMs, 1000);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 1000);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        window.selectPage(Page::Memory);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        window.selectPage(Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        tick(2000ms);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);

        // 3. Rapid paused switches cancel the first seed and coalesce replacements.
        window.setCpuInterval(Interval::Paused);
        window.setMemoryInterval(Interval::Paused);
        QSignalSpy finished(&window.m_watcher, &QFutureWatcherBase::finished);
        window.selectPage(Page::Cpu);
        window.selectPage(Page::Memory);
        window.selectPage(Page::Cpu);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_watcher.result().task.background);
        QCOMPARE(finished.size(), 2);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);

        // 4. Showing paused Memory restarts shared recording only.
        window.hide();
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        window.show();
        QTRY_VERIFY(window.windowHandle()->isExposed());
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_watcher.result().task.background);
        QCOMPARE(finished.size(), 3);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);

        // 5. Minimize + change Memory interval while minimized + suspend gap.
        window.showMinimized();
        window.setMemoryInterval(Interval::FiveSeconds);
        QVERIFY(!window.m_samplingCadence && !window.m_timer->isActive());
        now.monotonic += 1s;
        now.boottime += 30s; // Suspend while minimized.
        window.showNormal();
        QTRY_VERIFY(window.m_timer->isActive() && !window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 5000);
        tick(5000ms);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 5000);
        QVERIFY(window.m_memoryHistory.last().breakBefore);
        QVERIFY(window.m_cpuHistory.last().breakBefore);

        // 6. Hide + change Memory interval while hidden -> takes effect on show.
        window.hide();
        window.setMemoryInterval(Interval::OneSecond);
        QVERIFY(!window.m_samplingCadence && !window.m_timer->isActive());
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        window.show();
        QTRY_VERIFY(window.m_timer->isActive() && !window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 1000);
        tick(1000ms);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 1000);
        QVERIFY(window.m_memoryHistory.last().breakBefore);
        QVERIFY(window.m_cpuHistory.last().breakBefore);

        // 7. Pause on Memory survives visit to Applications + off-page unpause.
        window.setMemoryInterval(Interval::Paused);
        window.selectPage(Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        tick(2000ms);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        // Off-page resume must also preserve both histories.
        window.setMemoryInterval(Interval::TwoSeconds);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        tick(2000ms);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        tick(2000ms);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
    }

    void memoryIntervalChangeWhileRunning()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        int ticks = 0;
        const auto stat = [&] {
            ++ticks;
            const auto counters = QByteArray::number(10 * ticks) + " 0 0 " + QByteArray::number(10 * ticks) + '\n';
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat();
        About::CpuSampleTime now{8s, 10s};
        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        window.m_machine = About::readMachineInfo(fixture.paths);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
                                                                     [&now] { return now; });
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);

        now.monotonic += 2s;
        now.boottime += 2s;
        stat();
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 2000);
        QVERIFY(!window.m_memoryHistory.last().breakBefore);

        // Change interval late in the tick (1.7 s into 2 s): seed re-baselines memory gap (#118),
        // adds no point, adds no break, and next regular point carries the new cadence.
        const std::array sequence{Interval::HalfSecond, Interval::OneSecond, Interval::FiveSeconds, Interval::TwoSeconds};
        int expectedCount = 1;
        for (const auto next : sequence) {
            now.monotonic += 1700ms;
            now.boottime += 1700ms;
            stat();
            window.setMemoryInterval(next);
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
            QCOMPARE(window.m_timer->interval(), int(next));
            QCOMPARE(window.m_memoryHistory.size(), expectedCount);
            QCOMPARE(window.m_cpuHistory.size(), expectedCount);
            QVERIFY(!window.m_memoryResumeBreak);
            QVERIFY(!window.m_usageBreakPending);

            const std::chrono::milliseconds cadence{int(next)};
            now.monotonic += cadence;
            now.boottime += cadence;
            stat();
            window.refresh();
            ++expectedCount;
            QTRY_COMPARE(window.m_memoryHistory.size(), expectedCount);
            QCOMPARE(window.m_memoryHistory.last().cadenceMs, int(next));
            QCOMPARE(window.m_cpuHistory.last().cadenceMs, int(next));
            QVERIFY(!window.m_memoryHistory.last().breakBefore);
            QVERIFY(!window.m_cpuHistory.last().breakBefore);
        }
    }

    void memoryIntervalTransitions_data()
    {
        QTest::addColumn<QByteArray>("phase");
        QTest::addColumn<bool>("pause");
        for (const QByteArray phase : {"queued", "running", "finished"}) {
            QTest::newRow((phase + "-rate").constData()) << phase << false;
            QTest::newRow((phase + "-pause-resume").constData()) << phase << true;
        }
    }

    void memoryIntervalTransitions()
    {
        QFETCH(QByteArray, phase);
        QFETCH(bool, pause);
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using Kind = Window::SampleKind;
        Fixture f;
        const auto writeMem = [&](int availKib) {
            f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: " + QByteArray::number(availKib) + " kB\n");
        };
        const auto stat = [&](int busy, int idle) {
            const auto counters = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + '\n';
            f.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters + "intr 0\n");
        };
        writeMem(400);
        stat(100, 100);
        std::atomic_bool gate = false;
        QSemaphore entered, unblock;
        auto *pool = QThreadPool::globalInstance();
        const int previous = pool->maxThreadCount();
        Window window(f.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        const auto release = qScopeGuard([&] {
            unblock.release();
            pool->waitForDone();
            pool->setMaxThreadCount(previous);
        });
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        pool->start([&, paths = f.paths, machine = *window.m_machine] {
            window.m_cpuCollector = std::make_unique<About::CpuCollector>(paths, machine, [&] {
                if (gate.exchange(false)) {
                    entered.release();
                    unblock.acquire();
                }
                const auto clock = [](clockid_t id) {
                    timespec ts{};
                    clock_gettime(id, &ts);
                    return std::chrono::seconds(ts.tv_sec) + std::chrono::nanoseconds(ts.tv_nsec);
                };
                const auto before = clock(CLOCK_MONOTONIC);
                const auto boot = clock(CLOCK_BOOTTIME);
                const auto after = clock(CLOCK_MONOTONIC);
                return About::CpuSampleTime{after, boot, after - before};
            });
        });
        pool->waitForDone();
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        stat(125, 175);
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);
        QCOMPARE(window.m_cpuHistory.last().p, 25.);

        if (phase == "queued") {
            pool->setMaxThreadCount(1);
            pool->start([&] { entered.release(); unblock.acquire(); });
            QVERIFY(entered.tryAcquire(1, 2000));
        } else if (phase == "running") {
            gate = !pause;
        }
        // Complete the pause seed before gating the replacement foreground seed.
        if (pause) {
            window.setMemoryInterval(Interval::Paused);
            if (phase != "queued") {
                QTRY_VERIFY(!window.m_refreshActive);
                gate = phase == "running";
            }
            window.setMemoryInterval(Interval::FiveSeconds);
        } else {
            window.setMemoryInterval(Interval::FiveSeconds);
        }
        const auto replaced = window.m_stop.get_token();
        if (phase == "running")
            QVERIFY(entered.tryAcquire(1, 2000));
        if (phase == "finished") {
            for (int i = 0; i < 200 && !window.m_watcher.future().isFinished(); ++i)
                QTest::qSleep(5);
            QVERIFY(window.m_watcher.future().isFinished());
            QVERIFY(window.m_refreshActive);
        }
        if (pause) {
            window.setMemoryInterval(Interval::Paused);
            QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
            QCOMPARE(window.m_timer->interval(), 2000);
        }
        window.selectPage(Page::Applications);
        QCOMPARE(window.m_timer->interval(), 2000);
        window.selectPage(Page::Memory);
        window.setMemoryInterval(Interval::HalfSecond);
        QCOMPARE(window.m_timer->interval(), 500);
        QVERIFY(replaced.stop_requested());
        writeMem(300);
        stat(500, 500);
        unblock.release();
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        const auto finalSeed = window.m_watcher.result();
        QCOMPARE(finalSeed.task.kind, Kind::Seed);
        QCOMPARE(finalSeed.task.cadence.count(), 500);
        QCOMPARE(finalSeed.task.resetUsage, false);
        QVERIFY(finalSeed.task.resetPower && finalSeed.task.reopenMemory && finalSeed.seeded);
        QCOMPARE(window.m_memoryHistory.size(), 1);

        stat(580, 520);
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 2);
        QCOMPARE(window.m_memoryHistory.last().cadenceMs, 500);
        QCOMPARE(window.m_memoryHistory.last().inUseKib, 700);
        QCOMPARE(window.m_memoryHistory.last().breakBefore, false);
        QCOMPARE(window.m_cpuHistory.last().cadenceMs, 500);
        QCOMPARE(window.m_cpuHistory.last().p, 80.);
        QCOMPARE(window.m_cpuHistory.last().breakBefore, false);
    }

    void memorySettingsMenuIntervals()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\nintr 0\n");
        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);

        // Set distinct preferences before the menu is first built.
        window.setCpuInterval(Interval::OneSecond);
        window.setMemoryInterval(Interval::FiveSeconds);
        QVERIFY(!window.m_settingsMenu);

        // Check Apps (hidden), CPU (1 s checked), and Memory (5 s checked) heights and geometry.
        QTest::mouseClick(gear, Qt::LeftButton);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        auto *root = window.m_settingsMenu;
        auto *entry = root->actions().first();
        auto *submenu = entry->menu();
        QVERIFY(!entry->isVisible() && !root->actions()[1]->isVisible());
        const int appsHeight = root->height();
        QCOMPARE(root->mapToGlobal(QPoint(0, root->height())), gear->mapToGlobal(QPoint()));
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!root->isVisible());

        window.selectPage(Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QTest::mouseClick(gear, Qt::LeftButton);
        QTRY_VERIFY(root->isVisible());
        QVERIFY(entry->isVisible() && root->actions()[1]->isVisible());
        const int cpuHeight = root->height();
        QVERIFY(cpuHeight > appsHeight);
        QCOMPARE(root->mapToGlobal(QPoint(0, root->height())), gear->mapToGlobal(QPoint()));
        QVERIFY(submenu->actions()[2]->isChecked()); // 1 second
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!root->isVisible());

        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        fixture.write(u"proc/stat"_s, "cpu 125 0 0 175\ncpu0 125 0 0 175\nintr 0\n");
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);

        const std::array intervals{Interval::HalfSecond, Interval::OneSecond, Interval::TwoSeconds,
                                   Interval::FiveSeconds, Interval::Paused};
        const std::array labels{u"0.5 seconds"_s, u"1 second"_s, u"2 seconds"_s,
                                u"5 seconds"_s, u"Paused"_s};
        // First reselect checked 5 s, then activate each choice through QMenu dispatch.
        for (int i : {3, 0, 1, 2, 3, 4}) {
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(root->isVisible());
            QVERIFY(entry->isVisible() && root->actions()[1]->isVisible());
            QCOMPARE(root->height(), cpuHeight);
            QCOMPARE(root->mapToGlobal(QPoint(0, root->height())), gear->mapToGlobal(QPoint()));
            root->setActiveAction(entry);
            QTest::keyClick(root, Qt::Key_Right);
            QTRY_VERIFY(submenu->isVisible());

            const auto items = submenu->actions();
            QCOMPARE(items.size(), 7);
            QCOMPARE(items.first()->text(), u"Default (2 seconds)"_s);
            auto *group = items[0]->actionGroup();
            QVERIFY(group && group->isExclusive());
            for (size_t j = 0; j < intervals.size(); ++j) {
                const int index = j == 4 ? 6 : int(j) + 1;
                QCOMPARE(items[index]->text(), labels[j]);
                QCOMPARE(items[index]->isChecked(), window.m_memoryInterval == intervals[j]);
            }
            const bool same = window.m_memoryInterval == intervals[i];
            const auto timerId = window.m_timer->id();
            const auto token = window.m_stop.get_token();
            const auto previous = window.m_watcher.result();
            QVERIFY(previous.memoryGraph);
            const auto sample = previous.memoryGraph->time.monotonic;
            auto *choice = items[i == 4 ? 6 : i + 1];
            if (i % 2) {
                QTest::mouseClick(submenu, Qt::LeftButton, {}, submenu->actionGeometry(choice).center());
            } else {
                submenu->setActiveAction(choice);
                QTest::keyClick(submenu, Qt::Key_Return);
            }
            QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
            QCOMPARE(group->checkedAction(), choice);
            QCOMPARE(window.m_memoryInterval, intervals[i]);
            QCOMPARE(window.m_cpuInterval, Interval::OneSecond);
            if (same) {
                QCOMPARE(window.m_timer->id(), timerId);
                QVERIFY(window.m_stop.get_token() == token);
                QVERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
                QCOMPARE(window.m_watcher.result().memoryGraph->time.monotonic, sample);
            } else if (intervals[i] == Interval::Paused) {
                QTRY_VERIFY(!window.m_refreshActive);
                QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
                QCOMPARE(window.m_timer->interval(), 2000);
            } else {
                QCOMPARE(window.m_timer->interval(), int(intervals[i]));
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
            }
            QCOMPARE(window.m_memoryHistory.size(), 1);
        }

        // Late choice during aboutToHide on Memory -> CPU and CPU -> Memory must be ignored.
        for (const auto &[startPage, switchTarget] : {std::pair{Page::Memory, Page::Cpu},
                                                      std::pair{Page::Cpu, Page::Memory},
                                                      std::pair{Page::Memory, Page::Applications}}) {
            window.selectPage(startPage);
            QTRY_VERIFY(!window.m_refreshActive);
            const auto cpuBefore = window.m_cpuInterval;
            const auto memBefore = window.m_memoryInterval;
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(root->isVisible());
            root->setActiveAction(entry);
            QTest::keyClick(root, Qt::Key_Right);
            QTRY_VERIFY(submenu->isVisible());
            auto *choice = submenu->actions()[1]; // 0.5 seconds (neither page is 0.5 s).
            QSignalSpy triggered(choice, &QAction::triggered);
            auto conn = connect(root, &QMenu::aboutToHide, &window, [&window, switchTarget] {
                window.selectPage(switchTarget);
            });
            submenu->setActiveAction(choice);
            QTest::keyClick(submenu, Qt::Key_Return);
            disconnect(conn);
            QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
            QCOMPARE(window.m_page, switchTarget);
            QCOMPARE(triggered.size(), 1);
            QCOMPARE(window.m_cpuInterval, cpuBefore);
            QCOMPARE(window.m_memoryInterval, memBefore);
        }

        Window fresh(fixture.paths);
        fresh.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        QCOMPARE(fresh.m_cpuInterval, Interval::Inherit);
        QCOMPARE(fresh.m_memoryInterval, Interval::Inherit);
        QVERIFY(!fresh.m_settingsMenu);
    }

    void memoryHalfSecondDimmLimit()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        fixture.write(u"sys/class/hwmon/hwmon0/name"_s, "spd5118\n");
        fixture.write(u"sys/class/hwmon/hwmon0/temp1_input"_s, "36000\n");
        int ticks = 0;
        const auto stat = [&] {
            ++ticks;
            const auto counters = QByteArray::number(10 * ticks) + " 0 0 " + QByteArray::number(10 * ticks) + '\n';
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat();

        About::CpuSampleTime now{8s, 10s};
        std::atomic_int dimmReads = 0;
        Window window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        window.m_machine = About::readMachineInfo(fixture.paths);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
                                                                     [&now] { return now; });
        window.m_memoryCollector = std::make_unique<About::MemoryPageCollector>(
            *window.m_memoryReaders,
            [](const About::SystemPaths &) { return About::MemoryProperties{}; },
            [&now] { return now.boottime; },
            [&](const QString &) -> About::MemoryPageCollector::DimmReading {
                ++dimmReads;
                return {36000, 0};
            });
        window.setMemoryInterval(Interval::HalfSecond);
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 0); // Off Memory page: 0 reads.

        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 1); // Seed at t = 10.0 s.
        QCOMPARE(window.m_timer->interval(), 500);

        // 25 regular ticks at 500 ms (12.5 s): second DIMM read only at tick 20 (t = 20.0 s).
        for (int i = 1; i <= 25; ++i) {
            now.monotonic += 500ms;
            now.boottime += 500ms;
            stat();
            window.refresh();
            QTRY_COMPARE(window.m_memoryHistory.size(), i);
            QCOMPARE(window.m_memoryHistory.last().cadenceMs, 500);
            QVERIFY(!window.m_memoryHistory.last().breakBefore);
            QCOMPARE(dimmReads.load(), i < 20 ? 1 : 2);
        }

        // Switching off Memory stops DIMM reads even past 10 s.
        for (const auto page : {Page::Applications, Page::Cpu}) {
            window.selectPage(page);
            QTRY_VERIFY(!window.m_refreshActive);
            now.monotonic += 15s;
            now.boottime += 15s;
            stat();
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(dimmReads.load(), 2);
        }

        // Real-timer 0.5 s capture spacing on Memory.
        Window timed(fixture.paths);
        timed.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        timed.setMemoryInterval(Interval::HalfSecond);
        timed.selectPage(Page::Memory);
        timed.show();
        QTRY_VERIFY(timed.m_machine && !timed.m_refreshActive);
        const auto seedTime = timed.m_watcher.result().memoryGraph->time.monotonic;
        stat();
        QTRY_COMPARE(timed.m_memoryHistory.size(), 1);
        const auto elapsed = timed.m_memorySampleTime->monotonic - seedTime;
        QVERIFY2(elapsed >= 400ms && elapsed <= 750ms,
                 qPrintable(QString::number(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count())));
        QCOMPARE(timed.m_memoryHistory.last().cadenceMs, 500);
        QVERIFY(!timed.m_memoryHistory.last().breakBefore);
    }

    void memoryDimmBackoffPreservedOnVisibility_data()
    {
        QTest::addColumn<bool>("minimize");
        QTest::newRow("hide") << false;
        QTest::newRow("minimize") << true;
    }

    void memoryDimmBackoffPreservedOnVisibility()
    {
        QFETCH(bool, minimize);
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        using namespace std::chrono_literals;
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        fixture.write(u"sys/class/hwmon/hwmon0/name"_s, "spd5118\n");
        fixture.write(u"sys/class/hwmon/hwmon0/temp1_input"_s, "36000\n");
        int ticks = 0;
        const auto stat = [&] {
            ++ticks;
            const auto counters = QByteArray::number(10 * ticks) + " 0 0 " + QByteArray::number(10 * ticks) + '\n';
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters);
        };
        stat();

        About::CpuSampleTime now{8s, 10s};
        std::atomic_int dimmReads = 0;
        std::atomic_bool dimmFail = true;
        std::atomic_int dimmMilliDegrees = 38000;
        Window window(fixture.paths);
        stopWhenHidden(window);
        window.m_timer->disconnect(&window);
        window.m_machine = About::readMachineInfo(fixture.paths);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(fixture.paths, *window.m_machine,
                                                                     [&now] { return now; });
        window.m_memoryCollector = std::make_unique<About::MemoryPageCollector>(
            *window.m_memoryReaders,
            [](const About::SystemPaths &) { return About::MemoryProperties{}; },
            [&now] { return now.boottime; },
            [&](const QString &) -> About::MemoryPageCollector::DimmReading {
                ++dimmReads;
                if (dimmFail.load())
                    return {std::nullopt, EIO};
                return {dimmMilliDegrees.load(), 0};
            });
        window.show();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);

        // First read fails on Memory entry, then two more EIO failures 10 s apart reach back-off.
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 1);
        for (int attempt = 2; attempt <= 3; ++attempt) {
            now.monotonic += 10s;
            now.boottime += 10s;
            stat();
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(dimmReads.load(), attempt);
        }
        auto *dimm = window.m_memoryPage->findChild<QLabel *>(u"memoryDimmTemperature"_s);
        QVERIFY(dimm);
        QCOMPARE(dimm->text(), u"Unavailable"_s);

        // Fourth due tick while running stays stopped in back-off.
        now.monotonic += 10s;
        now.boottime += 10s;
        stat();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 3);

        // Hide/show or minimize/restore on the same running Memory page must preserve back-off (#121).
        if (minimize)
            window.showMinimized();
        else
            window.hide();
        QTRY_VERIFY(!window.m_samplingCadence);
        now.monotonic += 10s;
        now.boottime += 10s;
        stat();
        window.showNormal();
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 3);
        now.monotonic += 10s;
        now.boottime += 10s;
        stat();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 3);

        // Leaving Memory and coming back re-arms the sensor.
        dimmFail = false;
        window.selectPage(Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 3);
        now.monotonic += 10s;
        now.boottime += 10s;
        stat();
        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 4);
        QCOMPARE(dimm->text(), u"38 °C"_s);

        // Three new EIO failures put it back in back-off; explicit Pause then resume re-arms it.
        dimmFail = true;
        for (int attempt = 5; attempt <= 7; ++attempt) {
            now.monotonic += 10s;
            now.boottime += 10s;
            stat();
            window.refresh();
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(dimmReads.load(), attempt);
        }
        QCOMPARE(dimm->text(), u"Unavailable"_s);
        dimmFail = false;
        dimmMilliDegrees = 39000;
        window.setMemoryInterval(Interval::Paused);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(!window.m_samplingCadence);
        now.monotonic += 10s;
        now.boottime += 10s;
        stat();
        window.setMemoryInterval(Interval::TwoSeconds);
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive);
        QCOMPARE(dimmReads.load(), 8);
        QCOMPARE(dimm->text(), u"39 °C"_s);
    }

    void memoryPausedDropsInFlightResult()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        const QLocale previousLocale;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale::c());

        Fixture fixture;
        const auto writeMem = [&](int availKib) {
            fixture.write(u"proc/meminfo"_s,
                "MemTotal:       8388608 kB\n"
                "MemFree:        1048576 kB\n"
                "MemAvailable:   " + QByteArray::number(availKib) + " kB\n"
                "Buffers:         262144 kB\n"
                "Cached:          524288 kB\n"
                "Dirty:            65536 kB\n"
                "Writeback:            0 kB\n");
        };
        const auto stat = [&](int busy, int idle) {
            const auto counters = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + '\n';
            fixture.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters + "intr 0\n");
        };
        writeMem(4194304); // 4.0 GB in use, 4.0 GB available
        stat(100, 100);

        Window window(fixture.paths);
        window.m_timer->disconnect(&window);
        window.setLocale(QLocale::c());
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_samplingCadence && !window.m_refreshActive);

        window.selectPage(Page::Memory);
        QTRY_VERIFY(!window.m_refreshActive);
        stat(125, 175);
        window.refresh();
        QTRY_COMPARE(window.m_memoryHistory.size(), 1);
        QCOMPARE(window.m_cpuHistory.size(), 1);

        auto *inUse = window.m_memoryPage->findChild<QLabel *>(u"memoryInUse"_s);
        auto *available = window.m_memoryPage->findChild<QLabel *>(u"memoryAvailable"_s);
        auto *bar = window.m_memoryPage->findChild<QWidget *>(u"memoryCompositionBar"_s);
        auto *graph = window.m_memoryPage->findChild<QWidget *>(u"memoryGraph"_s);
        QVERIFY(inUse && available && bar && graph);
        QCOMPARE(inUse->text(), u"4.0 GB (0 MB)"_s);
        QCOMPARE(available->text(), u"4.0 GB"_s);
        const QString frozenBarDesc = bar->accessibleDescription();
        const QString frozenGraphDesc = graph->accessibleDescription();

        // Start a regular Memory tick with new fixture values, wait for worker
        // completion without spinning the GUI event loop, then Pause Memory.
        writeMem(2097152); // 6.0 GB in use, 2.0 GB available
        stat(175, 225);
        window.refresh();
        QVERIFY(window.m_refreshActive);
        for (int i = 0; i < 400 && !window.m_watcher.future().isFinished(); ++i)
            QTest::qSleep(5);
        QVERIFY(window.m_watcher.future().isFinished());
        QVERIFY(window.m_refreshActive); // Delivery to GUI still withheld.

        window.setMemoryInterval(Interval::Paused);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);

        // Deliver the finished watcher signal while Memory stays shown and Paused.
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_page, Page::Memory);
        QCOMPARE(inUse->text(), u"4.0 GB (0 MB)"_s);
        QCOMPARE(available->text(), u"4.0 GB"_s);
        QCOMPARE(bar->accessibleDescription(), frozenBarDesc);
        QCOMPARE(graph->accessibleDescription(), frozenGraphDesc);
        QCOMPARE(window.m_memoryHistory.size(), 1);
        QCOMPARE(window.m_cpuHistory.size(), 1);
    }

    void cpuSplitAcrossSeeds()
    {
        using Window = About::AboutWindow;
        using Page = Window::Page;
        Fixture f;
        f.hybridCpu();
        Window w(f.paths);
        const auto settled = [&] { return !w.m_refreshActive && !w.m_immediateSamplePending; };
        w.show();
        QTRY_VERIFY(settled());
        w.selectPage(Page::Cpu);
        QTRY_VERIFY(settled());
        QLabel *p = nullptr, *e = nullptr;
        for (auto *label : w.m_cpuPage->findChildren<QLabel *>()) {
            if (label->accessibleName() == u"P speed"_s)
                p = label;
            if (label->accessibleName() == u"E speed"_s)
                e = label;
        }
        QVERIFY(p && e);
        QVERIFY(p->isVisible() && e->isVisible());
        QVERIFY(w.m_cpuHistory.isEmpty());
        // Inspect the synchronous page return before the worker result can be delivered.
        w.selectPage(Page::Applications);
        QTRY_VERIFY(settled());
        w.selectPage(Page::Cpu);
        QVERIFY(p->isVisible() && e->isVisible());
        QTRY_VERIFY(settled());
        QVERIFY(w.m_cpuHistory.isEmpty());

        f.write(u"proc/stat"_s, "cpu 4 0 0 20\ncpu0 2 0 0 10\ncpu1 2 0 0 10\nintr 0\n");
        w.refresh();
        QTRY_VERIFY(settled());
        QCOMPARE(w.m_cpuHistory.size(), 1);
        QVERIFY(p->text().endsWith(u" GHz"_s) && e->text().endsWith(u" GHz"_s));

        // A new Plain CPU invalidates the split, even though the last point was hybrid.
        w.selectPage(Page::Applications);
        QTRY_VERIFY(settled());
        f.write(u"proc/stat"_s, "cpu 7 0 0 30\ncpu0 3 0 0 10\ncpu1 3 0 0 10\ncpu2 1 0 0 10\nintr 0\n");
        w.selectPage(Page::Cpu);
        QTRY_VERIFY(settled());
        QVERIFY(!p->isVisible() && !e->isVisible());
        w.selectPage(Page::Applications);
        QTRY_VERIFY(settled());
        w.selectPage(Page::Cpu);
        QVERIFY(!p->isVisible() && !e->isVisible());
        QTRY_VERIFY(settled());
        QVERIFY(!p->isVisible() && !e->isVisible());
        QCOMPARE(w.m_cpuHistory.size(), 1);
    }

    void cpuPowerErrorFits()
    {
        using Window = About::AboutWindow;
        Fixture f;
        f.hybridCpu();
        f.write(u"sys/class/hwmon/hwmon0/name"_s, "coretemp\n");
        f.write(u"sys/class/hwmon/hwmon0/temp1_label"_s, "Package id 0\n");
        f.write(u"sys/class/hwmon/hwmon0/temp1_input"_s, "42000\n");
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        const auto energy = u"sys/class/powercap/intel-rapl:0/energy_uj"_s;
        f.write(energy, "500000\n");
        Window w(f.paths);
        const auto settled = [&] { return !w.m_refreshActive && !w.m_immediateSamplePending; };
        w.show();
        QTRY_VERIFY(settled());
        w.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(settled());
        QLabel *power = nullptr;
        for (auto *label : w.m_cpuPage->findChildren<QLabel *>()) {
            if (label->accessibleName() == u"Power"_s)
                power = label;
        }
        QVERIFY(power && power->isVisible());
        QTRY_COMPARE(power->height(), power->sizeHint().height());
        const int narrow = w.minimumWidth();
        // Also start wide with a one-line error. The old minimum must grow
        // when resizing to the narrowest width without another sample.
        for (bool startWide : {false, true}) {
            if (startWide) {
                w.resize(narrow + 500, 1);
                QCoreApplication::processEvents();
            }
            f.write(energy, "bad\n");
            w.refresh();
            QTRY_VERIFY(settled());
            QVERIFY(power->text().contains(About::cpuPowerReasonText(About::CpuPowerReason::ReadFailed)));
            for (int width : {w.width(), narrow}) {
                w.resize(width, w.height());
                QCoreApplication::processEvents();
                QTRY_COMPARE(power->height(), power->heightForWidth(power->width()));
                QVERIFY(w.m_cpuPage->rect().contains(power->geometry()));
            }
            f.write(energy, "1000000\n");
            w.refresh();
            QTRY_VERIFY(settled());
            QCOMPARE(power->text(), u"—"_s);
            QTRY_COMPARE(power->height(), power->sizeHint().height());
        }
    }

    void intervalSettings()
    {
        using namespace About;
        using I = UpdateInterval;
        Fixture f;
        const auto dir = f.paths.path(u"config"_s);
        const auto path = u"config/platinum-task-managerrc"_s;
        const QByteArray cpu("[CPU]\nPreciseClocks=true\n");
        const QByteArray general("[General]\nDefaultUpdateIntervalMs=");
        for (const auto value : {"", "0", "0500", "500 ", "-1", "100", "1.0", "500\nDefaultUpdateIntervalMs=1000"}) {
            f.write(path, general + value + '\n' + cpu);
            const auto settings = ClockSettings::read(dir);
            QVERIFY(settings.precise);
            QCOMPARE(settings.interval, I::TwoSeconds);
        }
        for (const auto rate : UpdateRates) {
            f.write(path, cpu + cpu + general + QByteArray::number(int(rate)) + '\n');
            const auto settings = ClockSettings::read(dir);
            QVERIFY(!settings.precise);
            QCOMPARE(settings.interval, rate);
        }
        // Competing whole-file writes must leave one complete pair.
        bool first = false;
        std::thread writer([&] { first = ClockSettings::write(dir, {true, I::HalfSecond}); });
        const bool second = ClockSettings::write(dir, {false, I::FiveSeconds});
        writer.join();
        QVERIFY(first && second);
        const auto pair = ClockSettings::read(dir);
        QCOMPARE(pair.interval, pair.precise ? I::HalfSecond : I::FiveSeconds);
        f.write(path, cpu + general + "500\n");
        {
            Window w(f.paths);
            w.setPageInterval(Window::Page::Gpu, I::TwoSeconds);
            w.setMemoryInterval(I::Paused);
            QTRY_VERIFY(w.m_precise.has_value());
            QVERIFY(*w.m_precise);
            QCOMPARE(w.pageInterval(Window::Page::Cpu), I::HalfSecond);
            QCOMPARE(w.pageInterval(Window::Page::Gpu), I::TwoSeconds);
            QCOMPARE(w.pageInterval(Window::Page::Memory), I::Paused);
            w.m_preferencesAction->trigger();
            auto *dialog = w.m_preferences;
            auto *tabs = dialog->findChild<QTabBar *>();
            auto *combo = dialog->findChild<QComboBox *>(u"defaultInterval"_s);
            QVERIFY(tabs && combo && combo->isEnabled());
            QCOMPARE(combo->currentData().toInt(), 500);
            QCOMPARE(tabs->currentIndex(), 0);
            dialog->activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(dialog));
            combo->setFocus();
            QWheelEvent wheel(QPointF(2, 2), QPointF(combo->mapToGlobal(QPoint(2, 2))), {}, QPoint(0, -120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(combo, &wheel);
            QCOMPARE(combo->currentData().toInt(), 500);
            // Space opens the popup without contributing a space to type-ahead.
            QTest::keyClick(combo, Qt::Key_Space);
            QTRY_VERIFY(combo->view()->isVisible());
            QTest::keyClick(combo->view(), Qt::Key_5);
            QCOMPARE(combo->view()->currentIndex().row(), combo->findData(5000));
            QTest::keyClick(combo->view(), Qt::Key_Escape);
            QTRY_VERIFY(!combo->view()->isVisible());
            QCOMPARE(combo->currentData().toInt(), 500);
            // Alt+Down and Alt+Up open the popup without closing or activating (#402).
            QSignalSpy comboActivated(combo, &QComboBox::activated);
            for (const auto key : {Qt::Key_Down, Qt::Key_Up}) {
                QTest::keyClick(combo, key, Qt::AltModifier);
                QTRY_VERIFY(combo->view()->isVisible());
                QCOMPARE(comboActivated.count(), 0);
                QCOMPARE(combo->currentData().toInt(), 500);
                QTest::keyClick(combo->view(), Qt::Key_Escape);
                QTRY_VERIFY(!combo->view()->isVisible());
                QCOMPARE(comboActivated.count(), 0);
                QVERIFY(dialog->isVisible() && !w.m_saving);
            }
            for (const auto key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_Home, Qt::Key_End,
                                   Qt::Key_PageUp, Qt::Key_PageDown, Qt::Key_5}) {
                QTest::keyClick(combo, key);
                QTRY_VERIFY(combo->view()->isVisible());
                QTest::keyClick(combo->view(), Qt::Key_Escape);
                QTRY_VERIFY(!combo->view()->isVisible());
                QCOMPARE(combo->currentData().toInt(), 500);
                QCOMPARE(w.m_defaultInterval, I::HalfSecond);
                QVERIFY(dialog->isVisible() && !w.m_saving);
            }
            QTest::keyClick(combo, Qt::Key_End);
            QTest::keyClick(combo->view(), Qt::Key_Return);
            QTRY_COMPARE(w.m_defaultInterval, I::FiveSeconds);
            QCOMPARE(w.pageInterval(Window::Page::Network), I::FiveSeconds);
            QCOMPARE(w.pageInterval(Window::Page::Gpu), I::TwoSeconds);
            QCOMPARE(w.pageInterval(Window::Page::Memory), I::Paused);
            QCOMPARE(w.pageInterval(Window::Page::Processes), I::TwoSeconds);
            QCOMPARE(w.pageInterval(Window::Page::Applications), I::TwoSeconds);
            QTest::keyClick(combo, Qt::Key_Tab, Qt::ControlModifier);
            QTRY_COMPARE(tabs->currentIndex(), 1);
            QTest::keyClick(tabs, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_COMPARE(tabs->currentIndex(), 0);
            dialog->preciseChanged(false);
            dialog->intervalChanged(I::OneSecond);
        }
        const auto saved = ClockSettings::read(dir);
        QVERIFY(!saved.precise);
        QCOMPARE(saved.interval, I::OneSecond);
        Window fresh(f.paths);
        QTRY_VERIFY(fresh.m_precise.has_value());
        for (auto page : {Window::Page::Gpu, Window::Page::Network, Window::Page::Memory, Window::Page::Cpu}) {
            QCOMPARE(fresh.pageInterval(page), I::OneSecond);
            fresh.setPageInterval(page, I::OneSecond);
            fresh.applySettings({false, I::FiveSeconds});
            QCOMPARE(fresh.pageInterval(page), I::OneSecond);
            fresh.setPageInterval(page, I::Inherit);
            QCOMPARE(fresh.pageInterval(page), I::FiveSeconds);
            fresh.applySettings({false, I::OneSecond});
        }
    }

    void recordSettings()
    {
        using namespace About;
        using I = UpdateInterval;
        Fixture f;
        const auto dir = f.paths.path(u"config"_s);
        const auto path = u"config/platinum-task-managerrc"_s;
        const QByteArray old("[CPU]\nPreciseClocks=true\n[General]\nDefaultUpdateIntervalMs=500\n");
        const std::array<std::pair<QByteArray, bool RecordGraphs::*>, 6> keys{{
            {"RecordCpu=", &RecordGraphs::cpu}, {"RecordMemory=", &RecordGraphs::memory},
            {"RecordGpu=", &RecordGraphs::gpu}, {"RecordNetwork=", &RecordGraphs::network},
            {"RecordHidden=", &RecordGraphs::hidden}, {"RecordDisk=", &RecordGraphs::disk}}};
        const auto same = [](const UserSettings &s, const RecordGraphs &record) {
            return s.precise && s.interval == I::HalfSecond && s.record == record;
        };
        // No file, and a file from before the switches existed.
        QVERIFY(ClockSettings::read(dir).record == RecordGraphs{});
        f.write(path, old);
        QVERIFY(same(ClockSettings::read(dir), {}));
        for (const auto &[key, value] : keys) {
            RecordGraphs one, others{false, false, false, false, false, false};
            one.*value = false;
            others.*value = true;
            f.write(path, old + key + "false\n");
            QVERIFY2(same(ClockSettings::read(dir), one), key.constData());
            f.write(path, "[Other]\n" + key + "false\n" + old);
            QVERIFY2(same(ClockSettings::read(dir), {}), key.constData());
            f.write(path, "[CPU]\n" + key + "false\n" + old);
            QVERIFY2(same(ClockSettings::read(dir), {}), key.constData());
            // This key missing, repeated or broken, all others off.
            QByteArray rest = old;
            for (const auto &[name, unused] : keys)
                if (name != key)
                    rest += name + "false\n";
            f.write(path, rest);
            QVERIFY2(same(ClockSettings::read(dir), others), key.constData());
            for (const auto broken : {"", "False", "0", "no", "false ", " false", "fals", "falsee", "true", "garbage"}) {
                f.write(path, rest + key + broken + '\n');
                QVERIFY2(same(ClockSettings::read(dir), others), key + broken);
                f.write(path, old + key + broken + '\n' + rest.sliced(old.size()));
                QVERIFY2(same(ClockSettings::read(dir), others), key + broken);
            }
            f.write(path, rest + key + "false\n" + key + "false\n");
            QVERIFY2(same(ClockSettings::read(dir), others), key.constData());
        }
        for (int bits = 0; bits < 64; ++bits) {
            RecordGraphs record;
            for (size_t i = 0; i < keys.size(); ++i)
                record.*keys[i].second = bits & (1 << i);
            QVERIFY(ClockSettings::write(dir, {true, I::HalfSecond, record}));
            QVERIFY(same(ClockSettings::read(dir), record));
        }
        // The other two settings and the switches never overwrite each other.
        const RecordGraphs mixed{false, true, true, false, true, false};
        QVERIFY(ClockSettings::write(dir, {true, I::HalfSecond, mixed}));
        {
            Window w(f.paths);
            QTRY_VERIFY(w.m_precise.has_value());
            QVERIFY(same(w.settings(), mixed));
            w.m_preferencesAction->trigger();
            w.m_preferences->intervalChanged(I::OneSecond);
            w.m_preferences->preciseChanged(false);
            QVERIFY(w.settings().record == mixed);
        }
        auto saved = ClockSettings::read(dir);
        QVERIFY(!saved.precise && saved.interval == I::OneSecond && saved.record == mixed);
    }

    void intervalDefaultMenu()
    {
        using Page = Window::Page;
        using I = Window::PageInterval;
        Fixture f;
        Window w(f.paths);
        w.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        w.m_timer->disconnect(&w);
        w.show();
        QTRY_VERIFY(w.m_precise.has_value() && w.m_samplingCadence);
        w.selectPage(Page::Cpu);
        settleSamples(w);
        QSignalSpy started(&w.m_watcher, &QFutureWatcherBase::started);
        w.applySettings({true, I::HalfSecond});
        settleSamples(w);
        QCOMPARE(started.count(), 1);
        QCOMPARE(w.m_timer->interval(), 500);
        w.setCpuInterval(I::HalfSecond);
        w.applySettings({true, I::FiveSeconds});
        QCOMPARE(w.m_timer->interval(), 500);
        w.openSettingsMenu();
        auto *menu = w.m_settingsMenu->actions().first()->menu();
        QCOMPARE(menu->actions().first()->text(), u"Default (5 seconds)"_s);
        QVERIFY(menu->actions()[1]->isChecked());
        w.applySettings({true, I::OneSecond});
        QCOMPARE(menu->actions().first()->text(), u"Default (1 second)"_s);
        menu->actions().first()->trigger();
        QCOMPARE(w.m_timer->interval(), 1000);
        w.m_settingsMenu->hide();
        w.setCpuInterval(I::Paused);
        w.applySettings({false, I::FiveSeconds});
        QVERIFY(!w.m_samplingCadence);
        QVERIFY(!QFileInfo::exists(f.paths.path(u"config/platinum-task-managerrc"_s)));
    }

    void preciseSettings()
    {
        using About::ClockSettings;
        Fixture f;
        f.clockFiles();
        const auto dir = f.paths.path(u"config"_s);
        const auto file = u"config/platinum-task-managerrc"_s;
        QVERIFY(!ClockSettings::read(dir).precise);
        for (auto value : {"", "false", "True", "fals", "2", "garbage", "1", "true ", " true", "true\nPreciseClocks=true"}) {
            f.write(file, QByteArray("[CPU]\nPreciseClocks=") + value + '\n');
            QVERIFY(!ClockSettings::read(dir).precise);
        }
        f.write(file, QByteArrayLiteral("[CPU]\nPreciseClocks=true\n\0"));
        QVERIFY(!ClockSettings::read(dir).precise);
        f.write(file, "[CPU]\nPreciseClocks=true\n[other]\n[CPU]\nPreciseClocks=true\n");
        QVERIFY(!ClockSettings::read(dir).precise);
        f.write(file, "[other]\nPreciseClocks=true\n");
        QVERIFY(!ClockSettings::read(dir).precise);
        f.write(file, "[CPU]\nPreciseClocks=true\n" + QByteArray(4096, ' '));
        QVERIFY(!ClockSettings::read(dir).precise);
        const auto nested = f.paths.path(u"missing/config"_s);
        QVERIFY(ClockSettings::write(nested, {true}));
        QVERIFY(ClockSettings::read(nested).precise);
        QVERIFY(QFile::remove(f.paths.path(file)));
        QVERIFY(QFile::link(nested + u"/platinum-task-managerrc"_s, f.paths.path(file)));
        QVERIFY(!ClockSettings::read(dir).precise);
        QVERIFY(ClockSettings::write(dir, {false}));
        QVERIFY(ClockSettings::read(nested).precise);
        QVERIFY(ClockSettings::write(dir, {true}));
        QVERIFY(ClockSettings::read(dir).precise);
        {
            Window w(f.paths);
            w.m_preferencesAction->trigger();
            w.m_preferences->setLocalBaseForTest(3700);
            w.m_preferences->showAccess(f.paths);
            w.m_preferences->findChild<QTabBar *>()->setCurrentIndex(1);
            auto *check = w.m_preferences->findChild<QAbstractButton *>(u"preciseClocks"_s);
            auto *note = w.m_preferences->findChild<QLabel *>(u"preciseNote"_s);
            QVERIFY(check && note);
            if (!w.m_precise) {
                QVERIFY(!check->isEnabled());
                QCOMPARE(note->text(), u"Loading…"_s);
                check->click();
                QVERIFY(!check->isChecked());
            }
            QTRY_VERIFY(check->isEnabled());
            QVERIFY(check->isChecked());
            for (int i = 0; i < 51; ++i)
                check->click();
        }
        QFile saved(f.paths.path(file));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), QByteArray("[CPU]\nPreciseClocks=false\n[General]\nDefaultUpdateIntervalMs=2000\n"
                                              "RecordCpu=true\nRecordMemory=true\nRecordDisk=true\nRecordGpu=true\n"
                                              "RecordNetwork=true\nRecordHidden=true\n"));
        saved.close();
        QCOMPARE(QDir(dir).entryList(QDir::Files | QDir::Hidden).size(), 1);
        Window w(f.paths);
        QTRY_VERIFY(w.m_precise.has_value());
        QVERIFY(!*w.m_precise);
        QVERIFY(saved.remove());
        QVERIFY(QDir().mkdir(saved.fileName())); // force rename failure
        w.m_preferencesAction->trigger();
        w.m_preferences->setLocalBaseForTest(3700);
        w.m_preferences->showAccess(f.paths);
        w.m_preferences->findChild<QTabBar *>()->setCurrentIndex(1);
        QTRY_VERIFY(w.m_preferences->findChild<QAbstractButton *>(u"preciseClocks"_s)->isEnabled());
        w.m_preferences->findChild<QAbstractButton *>(u"preciseClocks"_s)->click();
        w.m_preferences->close();
        QTRY_VERIFY(w.m_saveFailed);
        w.m_preferencesAction->trigger();
        w.m_preferences->setLocalBaseForTest(3700);
        w.m_preferences->showAccess(f.paths);
        w.m_preferences->findChild<QTabBar *>()->setCurrentIndex(1);
        QVERIFY(w.m_preferences->findChild<QLabel *>(u"preferencesSaveError"_s)->isVisible());
        auto *tabs = w.m_preferences->findChild<QTabBar *>();
        tabs->setCurrentIndex(0);
        auto *retry = w.m_preferences->findChild<QPushButton *>(u"preferencesRetry"_s);
        QVERIFY(retry && retry->isVisible());
        retry->setFocus();
        QTest::keyClick(retry, Qt::Key_Space);
        QVERIFY(!retry->isEnabled() && retry->isVisible());
        QTRY_VERIFY(retry->isEnabled() && w.m_saveFailed);
        QVERIFY(QDir().rmdir(saved.fileName()));
        retry->click();
        QTRY_VERIFY(!w.m_saveFailed && saved.exists());
        QVERIFY(!retry->isVisible());
        QVERIFY(ClockSettings::read(dir).precise);
        tabs->setCurrentIndex(1);
        QTRY_VERIFY(w.m_preferences->findChild<QAbstractButton *>(u"preciseClocks"_s)->isEnabled());
        w.m_preferences->findChild<QAbstractButton *>(u"preciseClocks"_s)->click();
        QTRY_VERIFY(!w.m_saving && !w.m_saveFailed && saved.exists());
        QVERIFY(!ClockSettings::read(dir).precise);
    }

    void preciseCounters()
    {
        using namespace About;
        Fixture f;
        f.clockFiles();
        const auto helper = u"usr/local/libexec/ptm-fixture-helper"_s;
        const auto pkexec = u"usr/bin/fixture-pkexec"_s;
        f.write(helper, "h");
        f.write(pkexec, "p");
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(helper)).constData(), 0755), 0);
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(pkexec)).constData(), 04755), 0);
        const auto log = f.paths.path(u"actions"_s);
        const auto cleanup = qScopeGuard([] {
            TestPriv::resetConfig();
            qunsetenv("PTM_FAKE_PKEXEC_MODE");
            qunsetenv("PTM_FAKE_PKEXEC_LOG");
        });
        TestPriv::setConfig({PrivEnvironment{f.paths.root, u'/' + helper, u'/' + pkexec, geteuid(), getegid()},
                             QCoreApplication::applicationDirPath() + u"/fake-pkexec"_s,
                             f.paths.path(u"fixture-helper"_s)});
        qputenv("PTM_FAKE_PKEXEC_LOG", QFile::encodeName(log));
        qputenv("PTM_FAKE_PKEXEC_MODE", "status0");
        Window w(f.paths);
        const auto live = u"proc/sys/kernel/perf_event_paranoid"_s;
        const auto record = u"run/platinum-task-manager.counters"_s;
        f.write(live, "2\n");
        w.m_preferencesAction->trigger();
        w.m_preferences->setLocalBaseForTest(3700);
        w.m_preferences->showAccess(f.paths);
        w.m_preferences->findChild<QTabBar *>()->setCurrentIndex(1);
        auto *dialog = w.m_preferences;
        auto *state = dialog->findChild<QLabel *>(u"counterPolicy"_s);
        auto *button = dialog->findChild<QAbstractButton *>(u"counterAction"_s);
        auto *message = dialog->findChild<QLabel *>(u"counterMessage"_s);
        QVERIFY(state && button && message);
        QTRY_COMPARE(state->text(), u"Unknown"_s); // no /run
        const auto check = [&](QByteArray value, QString expected, QString action = {}) {
            f.write(live, value);
            dialog->showAccess(f.paths);
            QTRY_COMPARE(state->text(), expected);
            QCOMPARE(button->isVisible(), expected != u"Unknown" && expected != u"Not available on this CPU");
            QCOMPARE(button->isEnabled(), !action.isEmpty());
            if (button->isVisible())
                QCOMPARE(button->isChecked(), action == u"Turn Off" || value.toInt() <= 0);
        };
        int activation = 0;
        const auto run = [&](const QString &expected) {
            QSignalSpy done(w.m_privAction, &PrivAction::finished);
            QSignalSpy toggles(button, &QAbstractButton::toggled);
            const bool before = button->isChecked();
            auto *iface = QAccessible::queryAccessibleInterface(button);
            QVERIFY(iface && iface->actionInterface() && iface->state().checkable);
            QCOMPARE(bool(iface->state().checked), before);
            QCOMPARE(button->accessibleName(), u"Hardware counters"_s);
            if (activation == 0)
                QTest::mouseClick(button, Qt::LeftButton);
            else if (activation == 1)
                QTest::keyClick(button, Qt::Key_Space);
            else
                iface->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
            ++activation;
            QCOMPARE(toggles.size(), 0);
            QCOMPARE(button->isChecked(), before);
            QVERIFY(!button->isEnabled());
            QTRY_COMPARE(done.size(), 1);
            QTRY_VERIFY(button->isEnabled());
            QVERIFY2(message->text().contains(expected), qPrintable(message->text()));
            dialog->resize(dialog->width(), 1);
            QTRY_VERIFY(message->height() >= message->heightForWidth(message->width()));
            QVERIFY(button->height() >= button->sizeHint().height());
        };
        const auto on = u"Turn On"_s, off = u"Turn Off"_s;
        f.write(record, "edited");
        check("abc", u"Unknown"_s);
        check("2", u"Changed outside this app"_s);
        QVERIFY(QFile::remove(f.paths.path(record)));
        check("-1", u"Allowed now, not by this app"_s);
        check("2", u"Off"_s, on);
        auto *details = dialog->findChild<QLabel *>(u"counterDetails"_s);
        QVERIFY(details && details->text().contains(u"untested"));
        QVERIFY(state->toolTip().contains(u"CPU speed") && state->toolTip().size() < 80);
        QVERIFY(details->text().contains(u"perf_event_paranoid"));
        QVERIFY(button->accessibleDescription().contains(u"Precise clocks"));
        run(u"allowed until restart"_s);
        f.write(record, QByteArray::fromStdString(Priv::recordText({std::string(32, 'a'), 2})));
        check("3", u"Changed outside this app (until restart)"_s);
        check("0", u"On until restart"_s, off);
        run(u"previous hardware counter"_s);
        check("2", u"Change didn't finish"_s, off);
        QVERIFY(details->text().contains(u"only remove"));
        run(u"previous hardware counter"_s);
        QFile output(log);
        QVERIFY(output.open(QIODevice::ReadOnly));
        QVERIFY(output.readLine().contains("\tcounters-on\t"));
        for (auto end : {"\t2\t0\n", "\t2\t2\n"}) {
            const auto line = output.readLine();
            QVERIFY(line.contains("\tcounters-off\t") && line.endsWith(end));
        }
        QVERIFY(output.atEnd());
        qputenv("PTM_FAKE_PKEXEC_MODE", "status6");
        run(u"Check Hardware counters"_s);
        // No CPUID base. Only the ordinary Off state may lose its warning.
        dialog->setLocalBaseForTest(0);
        auto *warning = dialog->findChild<QWidget *>(u"counterWarning"_s);
        check("0", u"On until restart"_s, off);
        QVERIFY(warning->isVisible());
        check("2", u"Change didn't finish"_s, off);
        QVERIFY(warning->isVisible());
        check("-1", u"Changed outside this app (until restart)"_s);
        check("3", u"Changed outside this app (until restart)"_s);
        check("bad", u"Unknown"_s);
        f.write(record, "edited");
        check("2", u"Changed outside this app"_s);
        check("0", u"Changed outside this app"_s);
        check("bad", u"Unknown"_s);
        QVERIFY(QFile::remove(f.paths.path(record)));
        check("0", u"Allowed now, not by this app"_s);
        QVERIFY(warning->isVisible());
        check("2", u"Not available on this CPU"_s);
        QVERIFY(!warning->isVisible());
        check("bad", u"Unknown"_s);
        f.write(record, QByteArray::fromStdString(Priv::recordText({std::string(32, 'a'), 2})));
        f.write(live, "2");
        QVERIFY(QFile::remove(f.paths.path(helper)));
        dialog->showAccess(f.paths);
        QTRY_COMPARE(state->text(), u"Change didn't finish"_s);
        QVERIFY(button->isVisible() && !button->isEnabled());
    }

    void preciseLifecycle()
    {
        using namespace About;
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        Fixture f;
        f.clockFiles();
        f.write(u"run/platinum-task-manager.counters"_s,
                QByteArray::fromStdString(Priv::recordText({std::string(32, 'a'), 2})));
        f.hybridCpu();
        Window w(f.paths);
        stopWhenHidden(w);
        w.m_timer->disconnect(&w);
        w.show();
        QTRY_VERIFY(w.m_machine && w.m_precise && !w.m_refreshActive);
        auto source = std::make_unique<TestClockEvents>();
        auto *events = source.get();
        std::chrono::nanoseconds offset{};
        w.m_cpuCollector = std::make_unique<CpuCollector>(f.paths, *w.m_machine, [&] {
            return CpuSampleTime{offset, offset};
        }, CpuCollector::FixtureFiles::Reopen, std::move(source));
        auto release = qScopeGuard([&] { events->resume.release(); });
        w.selectPage(Page::Cpu);
        settleSamples(w);
        w.m_preferencesAction->trigger();
        w.m_preferences->setLocalBaseForTest(3700);
        w.m_preferences->showAccess(f.paths);
        w.m_preferences->findChild<QTabBar *>()->setCurrentIndex(1);
        auto *dialog = w.m_preferences;
        auto *check = dialog->findChild<QAbstractButton *>(u"preciseClocks"_s);
        auto *state = dialog->findChild<QLabel *>(u"counterPolicy"_s);
        auto *details = dialog->findChild<QLabel *>(u"counterDetails"_s);
        QVERIFY(details);
        QTRY_VERIFY(details->text().contains(u"untested"));
        QVERIFY(check->accessibleDescription().contains(u"average speed"));
        check->click();
        settleSamples(w);
        QCOMPARE(events->opens, 4);
        QVERIFY(details->text().contains(u"access: allowed"));
        dialog->close();
        const auto old = w.m_clockGeneration;
        events->gate = true;
        w.refresh();
        QVERIFY(events->entered.tryAcquire(1, 2000));
        w.privilegesChanged();
        QVERIFY(w.m_stopCountersPending);
        QCOMPARE(w.m_counterAccess, CounterAccess::Untested);
        QVERIFY(w.m_clockGeneration != old);
        QVERIFY(fcntl(events->leader, F_GETFD) >= 0);
        events->resume.release();
        w.m_watcher.waitForFinished();
        QCoreApplication::sendPostedEvents(&w.m_watcher);
        QVERIFY(w.m_refreshActive);
        QCOMPARE(w.m_watcher.result().task.kind, Window::SampleKind::StopCounters);
        QCOMPARE(fcntl(events->leader, F_GETFD), -1);
        settleSamples(w);
        QCOMPARE(events->opens, 8);
        f.write(u"proc/stat"_s, "cpu 6 0 0 20\ncpu0 3 0 0 10\ncpu1 3 0 0 10\nintr 0\n");
        offset += std::chrono::seconds(2);
        w.refresh();
        settleSamples(w);
        QVERIFY(w.m_cpuReadings[0].clockNote == CpuClockNote::Precise);
        w.setPageInterval(Page::Cpu, Interval::Paused);
        settleSamples(w);
        QCOMPARE(fcntl(events->leader, F_GETFD), -1);
        const auto reads = events->reads;
        w.changeCpuView(true);
        QCOMPARE(w.m_cpuReadings[0].clockNote, CpuClockNote::Precise);
        w.refresh();
        settleSamples(w);
        QCOMPARE(events->reads, reads);
        w.setPageInterval(Page::Cpu, Interval::TwoSeconds);
        settleSamples(w);
        QCOMPARE(events->opens, 12);
        w.selectPage(Page::Applications);
        w.selectPage(Page::Cpu);
        settleSamples(w);
        QCOMPARE(events->opens, 16);
        const auto live = u"proc/sys/kernel/perf_event_paranoid"_s;
        // Keep the worker at 0 while the fresh Preferences read reports
        // 2. A less restrictive seed cannot reopen or trigger a loop.
        f.write(live, "2");
        w.m_preferencesAction->trigger();
        QTRY_COMPARE(state->text(), u"Change didn't finish"_s);
        settleSamples(w);
        QCOMPARE(w.m_counterStatus.reason, CpuClockReason::Permission);
        const auto blocked = w.m_clockGeneration;
        QCoreApplication::processEvents();
        settleSamples(w);
        QCOMPARE(w.m_clockGeneration, blocked);
        QCOMPARE(events->opens, 16);
        QCOMPARE(fcntl(events->leader, F_GETFD), -1);
        QVERIFY(check->isChecked() && !check->isEnabled());
        f.write(live, "0");
        events->live = 0;
        offset += std::chrono::seconds(61);
        w.refresh();
        settleSamples(w);
        QTRY_COMPARE(state->text(), u"On until restart"_s);
        QVERIFY(check->isEnabled() && check->isChecked());
        QCOMPARE(events->opens, 20);
        events->memberError = EOPNOTSUPP;
        w.privilegesChanged();
        settleSamples(w);
        QVERIFY(check->isEnabled());
        QVERIFY(check->accessibleDescription().contains(u"Not supported"));
        w.refresh();
        settleSamples(w);
        QCOMPARE(w.m_clockPolicy.rejection, CpuClockReason::Unsupported);
        QVERIFY(check->isChecked() && !check->isEnabled());
        const auto rejectedGeneration = w.m_clockGeneration;
        dialog->close();
        w.m_preferencesAction->trigger();
        QTRY_COMPARE(state->text(), u"On until restart"_s);
        QVERIFY(!check->isEnabled());
        QVERIFY(dialog->findChild<QWidget *>(u"counterWarning"_s)->isVisible());
        QVERIFY(dialog->findChild<QAbstractButton *>(u"counterAction"_s)->isChecked());
        QCOMPARE(w.m_clockGeneration, rejectedGeneration);
        events->memberError = 0;
        w.selectPage(Page::Applications);
        w.selectPage(Page::Cpu);
        settleSamples(w);
        QCOMPARE(events->opens, 24);
        f.write(u"proc/stat"_s, "cpu 9 0 0 25\ncpu0 6 0 0 15\nintr 0\n");
        w.refresh();
        settleSamples(w);
        QVERIFY(check->isEnabled() && check->isChecked());
        QCOMPARE(events->opens, 26);
        Window::Refresh stale;
        stale.task.page = Page::Cpu;
        stale.task.precise = true;
        stale.task.clockGeneration = rejectedGeneration;
        stale.cpu.emplace().clockPolicy.refused = 0;
        w.applyResult(stale);
        QVERIFY(!w.m_clockPolicy.refused);
        w.hide();
        settleSamples(w);
        QVERIFY(!w.recording());
        QCOMPARE(fcntl(events->leader, F_GETFD), -1);
        QVERIFY(!w.m_stopCountersPending);
    }


    void preciseAvailability()
    {
        using namespace About;
        using Reason = CpuClockReason;
        Fixture f;
        f.clockFiles();
        QDir().mkpath(f.paths.path(u"run"_s));
        Preferences dialog(nullptr);
        dialog.preciseChanged = [](bool) {};
        dialog.setLocalBaseForTest(3700);
        auto *check = dialog.findChild<QAbstractButton *>(u"preciseClocks"_s);
        auto *note = dialog.findChild<QLabel *>(u"preciseNote"_s);
        auto *save = dialog.findChild<QLabel *>(u"preferencesSaveError"_s);
        auto *state = dialog.findChild<QLabel *>(u"counterPolicy"_s);
        auto *details = dialog.findChild<QLabel *>(u"counterDetails"_s);
        const auto live = u"proc/sys/kernel/perf_event_paranoid"_s;
        const auto show = [&](QString expected) {
            dialog.showAccess(f.paths);
            dialog.findChild<QTabBar *>()->setCurrentIndex(1);
            QTRY_COMPARE(state->text(), expected);
        };
        dialog.setClockState({}, CounterAccess::Untested, {}, true);
        show(u"Allowed now, not by this app"_s);
        QCOMPARE(note->text(), u"Loading…"_s);
        QVERIFY(!save->isVisible() && !check->isEnabled() && !check->isChecked());
        for (bool on : {false, true}) {
            ClockPolicy policy;
            const auto verify = [&](QString hint, bool enabled = false, ClockStatus status = {}) {
                dialog.setClockState(on, CounterAccess::Untested, status, true, policy);
                QCOMPARE(note->text(), hint);
                QCOMPARE(note->isVisible(), !hint.isEmpty());
                QCOMPARE(check->isChecked(), on);
                QCOMPARE(check->isEnabled(), enabled);
                QVERIFY(check->accessibleDescription().contains(hint));
                QVERIFY(save->isVisible() && check->accessibleDescription().contains(save->text()));
            };
            verify({}, true);
            policy.refused = 0;
            verify(u"This system refused hardware counters."_s);
            policy.rejection = Reason::Reference;
            verify(u"Couldn't confirm this CPU's reference clock."_s);
            policy.rejection = Reason::Unsupported;
            verify(u"Precise clocks aren't supported on this CPU."_s);
            policy = {};
            verify(on ? u"Too many open files."_s : QString(), true, {Reason::Files});
            verify(on ? u"A CPU went offline."_s : QString(), true, {Reason::Offline});
            verify({}, true, {Reason::Starting});
            f.write(live, "2");
            dialog.showAccess(f.paths);
            dialog.findChild<QTabBar *>()->setCurrentIndex(1);
            if (state->text() == u"Checking…")
                verify(u"Checking…"_s);
            QTRY_COMPARE(state->text(), u"Off"_s);
            verify(u"Turn on hardware counters to use this."_s);
            policy.capable = true;
            verify({}, true);
            f.write(live, "bad");
            show(u"Unknown"_s);
            verify({}, true);
            policy.capable = false;
            verify(u"Can't tell whether hardware counters are allowed."_s);
            f.write(live, "0");
            show(u"Allowed now, not by this app"_s);
            verify({}, true);
        }
        f.write(live, "2");
        const auto pmu = u"sys/bus/event_source/devices/msr/"_s;
        for (const auto &file : {u"type"_s, u"events/aperf"_s, u"events/mperf"_s}) {
            const auto path = QFile::encodeName(f.paths.path(pmu + file));
            struct stat st{};
            QCOMPARE(::stat(path.constData(), &st), 0);
            failedPmuRead = st.st_ino;
            auto reset = qScopeGuard([] { failedPmuRead = 0; });
            show(u"Unknown"_s);
            for (bool pending : {false, true}) {
                ClockPolicy policy;
                policy.referencePending = pending;
                policy.rejection = pending ? Reason::None : Reason::Reference;
                dialog.setClockState(true, CounterAccess::Unavailable, {Reason::Reference}, false, policy);
                QCOMPARE(note->text(), u"Can't tell whether this CPU supports precise clocks."_s);
                QVERIFY(check->accessibleDescription().contains(note->text()));
                QVERIFY(!check->isEnabled() && check->isChecked());
            }
            dialog.setClockState(true, CounterAccess::Untested, {}, false);
            failedPmuRead = 0;
            QCOMPARE(::chmod(path.constData(), 0000), 0);
            show(u"Unknown"_s);
            QVERIFY(QFile::remove(QString::fromUtf8(path)));
            show(u"Not available on this CPU"_s);
            QCOMPARE(note->text(), u"Precise clocks aren't supported on this CPU."_s);
            QVERIFY(!check->isEnabled() && check->isChecked());
            QVERIFY(details->text().contains(u"APERF and MPERF"));
            QVERIFY(!details->text().contains(u"Turn On") && !details->text().contains(u"Turn Off"));
            f.clockFiles();
            f.write(live, "2");
        }
        // The files exist but not in a format the app can use (#380).
        f.write(pmu + u"events/aperf"_s, "event=0x01,umask=0x00");
        show(u"Not available on this CPU"_s);
        QVERIFY(details->text().contains(u"can't use on this system") && !details->text().contains(u"Turn On"));
        f.clockFiles();
        f.write(live, "2");
        // An AMD CPU: the counters exist but the base clock isn't reported.
        dialog.setLocalBaseForTest(0);
        show(u"Not available on this CPU"_s);
        QVERIFY(details->text().contains(u"CPUID leaf 0x16") && !details->text().contains(u"Turn On"));
    }

    void preferencesIcons()
    {
        Fixture f;
        About::Preferences dialog(nullptr);
        dialog.showAccess(f.paths);
        dialog.findChild<QTabBar *>()->setCurrentIndex(1);
        QList<QLabel *> labels;
        for (const auto &name : {u"cpuIcon"_s, u"powerIcon"_s, u"speedIcon"_s, u"infoIcon"_s,
                                 u"counterWarningIcon"_s, u"powerWarningIcon"_s, u"saveWarningIcon"_s,
                                 u"recordCpuIcon"_s, u"recordMemoryIcon"_s, u"recordDiskIcon"_s, u"recordNetworkIcon"_s,
                                 u"recordGpuIcon"_s, u"recordHiddenIcon"_s}) {
            auto *label = dialog.findChild<QLabel *>(name);
            QVERIFY(label);
            labels.append(label);
        }
        // Replace the displayed pixels so the check also works when the
        // system icon theme returns the same cached image on both requests.
        const auto reload = [&](auto change) {
            for (auto *label : labels)
                label->clear();
            change();
            for (auto *label : labels) {
                const auto image = label->pixmap();
                QVERIFY2(!image.isNull(), qPrintable(label->objectName()));
                QCOMPARE(image.devicePixelRatio(), dialog.devicePixelRatioF());
            }
            QCOMPARE(labels[4]->pixmap().cacheKey(), labels[5]->pixmap().cacheKey());
            QCOMPARE(labels[4]->pixmap().cacheKey(), labels[6]->pixmap().cacheKey());
        };
        reload([&] {
            auto pal = dialog.palette();
            pal.setColor(QPalette::WindowText, QColor(33, 88, 155));
            dialog.setPalette(pal);
        });
        for (auto type : {QEvent::ThemeChange, QEvent::ApplicationPaletteChange, QEvent::DevicePixelRatioChange}) {
            reload([&] {
                QEvent event(type);
                QCoreApplication::sendEvent(&dialog, &event);
            });
        }
        reload([] { Q_EMIT KIconLoader::global()->iconChanged(KIconLoader::Desktop); });
    }

    // The CPU tab's icons load with its first visit, without moving anything.
    void preferencesLateIcons()
    {
        Fixture f;
        About::Preferences dialog(nullptr);
        dialog.showAccess(f.paths);
        QCoreApplication::processEvents();
        auto *tabs = dialog.findChild<QTabBar *>();
        const auto icon = [&](const QString &name) { return dialog.findChild<QLabel *>(name); };
        const QList late{icon(u"cpuIcon"_s), icon(u"powerIcon"_s), icon(u"speedIcon"_s), icon(u"infoIcon"_s),
                         icon(u"counterWarningIcon"_s), icon(u"powerWarningIcon"_s)};
        const auto loaded = [&] {
            return std::ranges::count_if(late, [](auto *label) { return !label->pixmap().isNull(); });
        };
        QCOMPARE(loaded(), 0);
        QVERIFY(!icon(u"recordCpuIcon"_s)->pixmap().isNull() && !icon(u"saveWarningIcon"_s)->pixmap().isNull());
        QList<QSize> hints;
        for (auto *label : late)
            hints << label->minimumSizeHint();
        const QSize opened = dialog.size();
        tabs->setCurrentIndex(1);
        QCOMPARE(loaded(), late.size());
        for (int i = 0; i < late.size(); ++i)
            QCOMPARE(late[i]->minimumSizeHint(), hints[i]);
        QCOMPARE(late[4]->minimumSizeHint(), QSize(16, 16));
        QCOMPARE(dialog.size(), opened);
        // Not loaded twice, and a change while hidden waits for the next visit.
        const auto key = late[0]->pixmap().cacheKey();
        tabs->setCurrentIndex(0);
        tabs->setCurrentIndex(1);
        QCOMPARE(late[0]->pixmap().cacheKey(), key);
        tabs->setCurrentIndex(0);
        for (auto *label : late)
            label->clear();
        auto pal = dialog.palette();
        pal.setColor(QPalette::WindowText, QColor(33, 88, 155));
        dialog.setPalette(pal);
        QCOMPARE(loaded(), 0);
        tabs->setCurrentIndex(1);
        QCOMPARE(loaded(), late.size());
        QCOMPARE(dialog.size(), opened);
    }

    // The heights a text remembers follow its text, font, style and margins.
    void preferencesTextHeights()
    {
        QWidget parent;
        auto *text = About::wrappedText(u"One two three four five six seven eight nine ten."_s);
        auto *plain = new QLabel(text->text());
        plain->setTextFormat(Qt::PlainText);
        plain->setWordWrap(true);
        for (auto *label : {text, plain}) {
            label->setParent(&parent);
            label->ensurePolished();
        }
        const auto same = [&] {
            for (int pass = 0; pass < 2; ++pass)
                for (int width : {60, 90, 60, 140, 400, 90, 60})
                    if (text->heightForWidth(width) != plain->heightForWidth(width))
                        return false;
            return text->heightForWidth(60) > text->heightForWidth(400);
        };
        QVERIFY(same());
        const auto change = [&](auto apply) {
            const int before = text->heightForWidth(60);
            for (auto *label : {text, plain})
                apply(label);
            return same() && text->heightForWidth(60) != before;
        };
        QVERIFY(change([](QLabel *l) { l->setText(l->text() + u" And a few more words to wrap."_s); }));
        QVERIFY(change([](QLabel *l) { auto f = l->font(); f.setPixelSize(31); l->setFont(f); }));
        QVERIFY(change([](QLabel *l) { l->setContentsMargins(3, 40, 3, 40); }));
        QVERIFY(change([](QLabel *l) { l->setStyleSheet(u"font-size: 11px"_s); }));
        const int before = text->heightForWidth(60);
        auto font = parent.font();
        font.setPixelSize(47);
        for (auto *label : {text, plain}) {
            label->setStyleSheet({});
            label->setFont({});
        }
        parent.setFont(font); // Inherited
        QVERIFY(same() && text->heightForWidth(60) != before);
    }

    void preferencesRecord()
    {
        using namespace About;
        Fixture f;
        Preferences dialog(nullptr);
        QList<RecordGraphs> changes;
        dialog.recordChanged = [&](const RecordGraphs &record) { changes << record; };
        const QStringList ids{u"recordCpu"_s, u"recordMemory"_s, u"recordDisk"_s, u"recordNetwork"_s, u"recordGpu"_s, u"recordHidden"_s};
        const QStringList names{u"CPU"_s, u"Memory"_s, u"Disk"_s, u"Network"_s, u"GPU"_s, u"When minimized or hidden"_s};
        const std::array values{&RecordGraphs::cpu, &RecordGraphs::memory, &RecordGraphs::disk, &RecordGraphs::network,
                                &RecordGraphs::gpu, &RecordGraphs::hidden};
        QList<QAbstractButton *> switches;
        for (const auto &id : ids) {
            switches << dialog.findChild<QAbstractButton *>(id);
            QVERIFY(switches.last());
        }
        dialog.showAccess(f.paths);
        for (auto *button : switches) {
            QVERIFY(!button->isEnabled()); // Until the settings are loaded.
            button->click();
        }
        QVERIFY(changes.isEmpty());
        const auto show = [&](const RecordGraphs &record, bool failed = false) {
            dialog.setClockState(false, CounterAccess::Untested, {}, failed, {}, UpdateInterval::TwoSeconds, false, record);
        };
        for (int i = 0; i < 6; ++i) {
            RecordGraphs record;
            record.*values[i] = false;
            show(record);
            for (int j = 0; j < 6; ++j) {
                QVERIFY(switches[j]->isEnabled());
                QCOMPARE(switches[j]->isChecked(), i != j);
            }
            // One click reports all six, with only this one changed.
            changes.clear();
            switches[i]->click();
            QVERIFY(changes == QList{RecordGraphs{}});
            switches[i]->click();
            QVERIFY(changes == (QList{RecordGraphs{}, record}));
        }
        const auto error = dialog.findChild<QLabel *>(u"preferencesSaveError"_s)->text();
        for (bool failed : {true, false}) {
            show({}, failed);
            for (int i = 0; i < 6; ++i) {
                auto *face = QAccessible::queryAccessibleInterface(switches[i]);
                QVERIFY(face);
                QCOMPARE(face->role(), QAccessible::CheckBox);
                QVERIFY(face->state().checkable && face->state().checked);
                QCOMPARE(face->text(QAccessible::Name), names[i]);
                const auto description = face->text(QAccessible::Description);
                QVERIFY(description.size() > 20);
                QCOMPARE(description.contains(error), failed);
            }
        }
        // Keyboard, in the order of the rows, always scrolled into view.
        dialog.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dialog));
        auto *scroll = dialog.findChild<QScrollArea *>(u"preferencesScroll"_s);
        auto *bar = scroll->verticalScrollBar();
        auto *tabs = dialog.findChild<QTabBar *>();
        const QSize opened = dialog.size();
        QVERIFY(dialog.frameGeometry().height() <= dialog.screen()->availableGeometry().height());
        for (bool small : {false, true}) {
            if (small) {
                dialog.resize(dialog.width(), 1);
                QCoreApplication::processEvents();
                QTRY_VERIFY(bar->maximum() > 0);
            }
            dialog.findChild<QComboBox *>(u"defaultInterval"_s)->setFocus();
            for (int i = 0; i < 6; ++i) {
                QTest::keyClick(dialog.focusWidget(), Qt::Key_Tab);
                QCOMPARE(dialog.focusWidget(), switches[i]);
                QVERIFY(scroll->viewport()->rect().contains(
                    QRect(switches[i]->mapTo(scroll->viewport(), QPoint()), switches[i]->size())));
                changes.clear();
                QTest::keyClick(switches[i], Qt::Key_Space);
                QCOMPARE(changes.size(), 1);
                QVERIFY(!(changes.last().*values[i]));
                QTest::keyClick(switches[i], Qt::Key_Space);
                QVERIFY(changes.last() == RecordGraphs{});
            }
        }
        // Clicking never resizes, both tabs share one size, nothing is cut off.
        dialog.resize(opened);
        QCoreApplication::processEvents();
        for (auto *button : switches) {
            QTest::mouseClick(button, Qt::LeftButton);
            QCoreApplication::processEvents();
            QCOMPARE(dialog.size(), opened);
        }
        for (int tab : {1, 0, 1, 0}) {
            tabs->setCurrentIndex(tab);
            for (int n = 0; n < 4; ++n)
                QCoreApplication::processEvents();
            QCOMPARE(dialog.size(), opened);
        }
        const auto checkLabels = [&] {
            auto *general = switches[0]->parentWidget()->parentWidget();
            int seen = 0;
            for (auto *label : general->findChildren<QLabel *>()) {
                if (label->wordWrap()) {
                    ++seen;
                    QVERIFY2(label->height() >= label->heightForWidth(label->width()), qPrintable(label->text()));
                }
            }
            QCOMPARE(seen, 14);
            QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
            QCOMPARE(scroll->widget()->height(), general->layout()->totalHeightForWidth(scroll->widget()->width()));
        };
        checkLabels();
        // Long names and large fonts wrap instead of widening the window.
        const int minimum = dialog.minimumWidth();
        for (auto *label : switches[0]->parentWidget()->findChildren<QLabel *>()) {
            if (names.contains(label->text())) {
                QCOMPARE(label->textFormat(), Qt::PlainText);
                label->setText(QStringList(20, u"<b>langer</b>"_s).join(u' '));
            }
        }
        QEvent translated(QEvent::LanguageChange); // Drops the measured heights.
        QCoreApplication::sendEvent(&dialog, &translated);
        for (int n = 0; n < 4; ++n)
            QCoreApplication::processEvents();
        QCOMPARE(dialog.minimumWidth(), minimum);
        QCOMPARE(dialog.width(), opened.width());
        checkLabels();
        auto font = dialog.font();
        font.setPointSize(20);
        dialog.setFont(font);
        for (int n = 0; n < 6; ++n)
            QCoreApplication::processEvents();
        checkLabels();
    }

    // The switches from the click to the file and to the graphs.
    void preferencesRecordSaves()
    {
        using namespace About;
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\n");
        const auto dir = f.paths.path(u"config"_s);
        const auto file = dir + u"/platinum-task-managerrc"_s;
        const auto button = [](Window &w, const QString &id) { return w.m_preferences->findChild<QAbstractButton *>(id); };
        QVERIFY(ClockSettings::write(dir, {true, UpdateInterval::OneSecond}));
        {
            Window w(f.paths);
            w.m_timer->disconnect(&w);
            w.show();
            QTRY_VERIFY(w.m_precise && w.m_firstResult && !w.m_refreshActive);
            w.m_preferencesAction->trigger();
            // Preferences covers the main window, which counts as hidden then.
            w.windowHandle()->setVisible(false);
            QTRY_VERIFY(!w.m_visibleSampling && w.recording());
            for (const auto &id : {u"recordCpu"_s, u"recordMemory"_s, u"recordDisk"_s, u"recordNetwork"_s, u"recordGpu"_s})
                button(w, id)->click();
            QVERIFY(!w.recording() && !w.m_timer->isActive());
            button(w, u"recordMemory"_s)->click();
            QVERIFY(w.recording() && w.m_timer->isActive() && w.recordMemory() && !w.recordCpu());
            button(w, u"recordHidden"_s)->click();
            QVERIFY(!w.recording());
            settleSamples(w);
            QVERIFY(w.m_saving);
        } // Quits right after the click. The last state is still written.
        auto saved = ClockSettings::read(dir);
        QVERIFY(saved.precise && saved.interval == UpdateInterval::OneSecond);
        QVERIFY(saved.record == (RecordGraphs{false, true, false, false, false, false}));

        Window w(f.paths);
        w.m_timer->disconnect(&w);
        QTRY_VERIFY(w.m_precise.has_value());
        QVERIFY(w.m_record == saved.record);
        w.m_preferencesAction->trigger();
        QVERIFY(!button(w, u"recordCpu"_s)->isChecked() && button(w, u"recordMemory"_s)->isChecked());
        QVERIFY(QFile::remove(file) && QDir().mkdir(file)); // force rename failure
        button(w, u"recordGpu"_s)->click();
        QTRY_VERIFY(w.m_saveFailed && !w.m_saving);
        QVERIFY(w.m_record.gpu); // Still applies for this session.
        auto *retry = w.m_preferences->findChild<QPushButton *>(u"preferencesRetry"_s);
        QVERIFY(retry->isVisible());
        QVERIFY(QDir().rmdir(file));
        retry->click();
        QTRY_VERIFY(!w.m_saveFailed && !w.m_saving);
        saved = ClockSettings::read(dir);
        QVERIFY(saved.precise && saved.record == (RecordGraphs{false, true, false, false, true, false}));
        // Setting the interval or precise clocks keeps the switches.
        w.m_preferences->intervalChanged(UpdateInterval::FiveSeconds);
        w.m_preferences->preciseChanged(false);
        QTRY_VERIFY(!w.m_saving);
        QVERIFY(w.m_record == saved.record);
        QTRY_VERIFY(ClockSettings::read(dir).record == saved.record && !ClockSettings::read(dir).precise);
        QCOMPARE(int(ClockSettings::read(dir).interval), 5000);
    }

    void preferencesWideState()
    {
        class Translator final : public QTranslator
        {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *source, const char *, int) const override
            {
                if (qstrcmp(source, "Not available on this CPU") == 0)
                    return u"Power readings are not available on this central processing unit"_s;
                return {};
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto removeTranslator = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        Fixture f;
        About::Preferences dialog(nullptr);
        auto *state = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        QVERIFY(state);
        dialog.showAccess(f.paths);
        const int generalWidth = dialog.minimumWidth();
        dialog.findChild<QTabBar *>()->setCurrentIndex(1);
        QCOMPARE(dialog.minimumWidth(), generalWidth);
        // The first paint may see a finished worker before its queued signal.
        // Reserve the full width even while the label still says “Checking…”.
        const auto answer = tr("Not available on this CPU");
        QVERIFY(answer.startsWith(u"Power readings"));
        QVERIFY(dialog.width() >= 460);
        QVERIFY(state->width() >= state->fontMetrics().size(Qt::TextSingleLine, answer).width());
        QTRY_COMPARE(state->text(), answer);
        QVERIFY(state->width() >= state->sizeHint().width());
        // Neither hidden action gets a slot to the right of the pill.
        QTRY_COMPARE(state->geometry().right(), state->parentWidget()->contentsRect().right()
                     - state->parentWidget()->layout()->contentsMargins().right());
    }

    void preferencesMinimumHeight()
    {
        using namespace About;
        Fixture f;
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        const auto energy = u"sys/class/powercap/intel-rapl:0/energy_uj"_s;
        f.write(energy, "1");
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(energy)).constData(), 0400), 0);
        f.write(u"proc/sys/kernel/perf_event_paranoid"_s, "0\n");
        f.write(u"run/platinum-task-manager.counters"_s,
                QByteArray::fromStdString(Priv::recordText({std::string(32, 'a'), 2})));
        Preferences dialog(nullptr);
        dialog.setClockState(true, CounterAccess::Granted, {}, false);
        dialog.showAccess(f.paths);
        dialog.findChild<QTabBar *>()->setCurrentIndex(1);
        // The result replaces "Checking…" without undoing the user's size.
        dialog.resize(dialog.width(), dialog.minimumHeight() + 20);
        const QSize checking = dialog.size();
        auto *policy = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        QVERIFY(policy);
        QTRY_VERIFY(policy->text() != u"Checking…");
        QCoreApplication::processEvents();
        QCOMPARE(dialog.size(), checking);
        auto *counters = dialog.findChild<QAbstractButton *>(u"counterAction"_s);
        auto *power = dialog.findChild<QAbstractButton *>(u"powerAction"_s);
        auto *details = dialog.findChild<QToolButton *>(u"counterToggle"_s);
        QVERIFY(counters && power && details);
        QTRY_VERIFY(counters->isVisible() && power->isVisible());
        QVERIFY(counters->isChecked());
        auto *pill = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        QVERIFY(pill);
        QTRY_COMPARE(power->x() - pill->geometry().right() - 1, 8);

        const auto checkFit = [&] {
            QCoreApplication::processEvents();
            for (auto *button : dialog.findChildren<QPushButton *>()) {
                if (button->isVisible())
                    QVERIFY2(button->height() >= button->sizeHint().height(), qPrintable(button->text()));
            }
            for (auto *label : dialog.findChildren<QLabel *>()) {
                if (label->isVisible() && label->wordWrap() && !label->text().isEmpty()
                    && !label->objectName().endsWith(u"Details"))
                    QVERIFY2(label->height() >= label->heightForWidth(label->width()), qPrintable(label->text()));
            }
            auto *area = dialog.findChild<QScrollArea *>();
            QVERIFY(dialog.minimumHeight() < area->widget()->height());
            QCOMPARE(area->horizontalScrollBar()->maximum(), 0);
        };
        // A second clamp must be accepted without another correction (#401).
        QVERIFY(dialog.windowHandle());
        dialog.windowHandle()->resize(checking);
        QCoreApplication::processEvents();
        QTRY_COMPARE(dialog.size(), checking);
        checkFit();
        const int narrow = dialog.minimumHeight();
        dialog.resize(dialog.width(), 1);
        checkFit();
        dialog.resize(dialog.width() * 2, 1);
        checkFit();
        QVERIFY(dialog.minimumHeight() <= narrow);
        dialog.resize(checking.width(), 1);
        checkFit();
        QCOMPARE(dialog.height(), narrow);
        dialog.setClockState(true, CounterAccess::Denied, {CpuClockReason::Permission}, true);
        dialog.resize(dialog.width(), 1);
        checkFit();
        QVERIFY(dialog.height() > narrow);
        auto font = dialog.font();
        font.setPointSize(16);
        dialog.setFont(font);
        QCoreApplication::processEvents();
        dialog.resize(1, 1);
        checkFit();
        details->click();
        dialog.resize(1, 1);
        checkFit();
        auto *powerDetails = dialog.findChild<QToolButton *>(u"powerToggle"_s);
        QVERIFY(powerDetails && powerDetails != details);
        powerDetails->click();
        QVERIFY(!details->isChecked());
        dialog.resize(1, 1);
        checkFit();
        powerDetails->click();
        checkFit();
    }

    // Spare height (a taller window, or a compositor that keeps the old
    // size after a warning hides) must not stretch the warning notes.
    void preferencesOneSize()
    {
        using namespace About;
        Fixture f;
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        f.write(u"sys/class/powercap/intel-rapl:0/energy_uj"_s, "1");
        Preferences dialog(nullptr);
        dialog.setClockState(true, CounterAccess::Granted, {}, false);
        dialog.showAccess(f.paths);
        auto *tabs = dialog.findChild<QTabBar *>();
        auto *scroll = dialog.findChild<QScrollArea *>(u"preferencesScroll"_s);
        auto *state = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        auto *toggle = dialog.findChild<QToolButton *>(u"counterToggle"_s);
        QVERIFY(tabs && scroll && state && toggle);
        QCoreApplication::processEvents();
        const auto switchTabs = [&](const char *when) {
            const QSize size = dialog.size();
            const QSize minimum = dialog.minimumSize();
            for (int i = 0; i < 4; ++i) {
                tabs->setCurrentIndex(1 - tabs->currentIndex());
                for (int n = 0; n < 4; ++n)
                    QCoreApplication::processEvents();
                QVERIFY2(dialog.size() == size && dialog.minimumSize() == minimum, when);
            }
        };
        // General opens at the size of the CPU page, before any probe.
        QCOMPARE(tabs->currentIndex(), 0);
        const QSize opened = dialog.size();
        tabs->setCurrentIndex(1);
        QCoreApplication::processEvents();
        QCOMPARE(dialog.size(), opened);
        QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
        QTRY_VERIFY(state->text() != u"Checking…");
        QCoreApplication::processEvents();
        QCOMPARE(dialog.size(), opened);
        QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
        switchTabs("after the result");

        // Details resize the window, and closing them restores it.
        toggle->click();
        QCoreApplication::processEvents();
        QVERIFY(dialog.height() > opened.height());
        switchTabs("with Details open");
        toggle->click();
        QCoreApplication::processEvents();
        QCOMPARE(dialog.size(), opened);

        for (const QSize size : {opened + QSize(90, 120), QSize(opened.width(), dialog.minimumHeight() + 30)}) {
            dialog.resize(size);
            QCoreApplication::processEvents();
            switchTabs("after a manual resize");
            // A repeated check must leave a chosen size alone too.
            dialog.refreshPolicy();
            QTRY_VERIFY(state->text() != u"Checking…");
            QCoreApplication::processEvents();
            QCOMPARE(dialog.size(), size);
        }

        // A change that finishes while General is shown leaves a message for
        // the CPU tab. Going back to read it must not resize the window (#408).
        for (const bool open : {false, true}) {
            tabs->setCurrentIndex(1);
            if (toggle->isChecked() != open)
                toggle->click();
            dialog.resize(opened);
            QCoreApplication::processEvents();
            tabs->setCurrentIndex(0);
            dialog.handleActionFinished(Priv::Action::CountersOn, Priv::Outcome::Status0, {});
            QCoreApplication::processEvents();
            QCOMPARE(dialog.size(), opened);
            tabs->setCurrentIndex(1);
            QTRY_VERIFY(state->text() != u"Checking…");
            QCoreApplication::processEvents();
            QCOMPARE(dialog.size(), opened);
            // While Details are closed the taller General tab leaves room.
            if (open)
                QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
        }
        toggle->click();
        dialog.handleActionFinished(Priv::Action::CountersOn, Priv::Outcome::Dismissed, {});
        QTRY_VERIFY(state->text() != u"Checking…");
        QCoreApplication::processEvents();

        // Messages that come and go must not add their height every time.
        int tallest = 0;
        for (int i = 0; i < 12; ++i) {
            dialog.handleActionFinished(Priv::Action::CountersOn,
                                        i % 2 ? Priv::Outcome::Dismissed : Priv::Outcome::Status6, {});
            QTRY_VERIFY(state->text() != u"Checking…");
            dialog.setClockState(true, CounterAccess::Granted, {}, i % 2 == 0);
            QCoreApplication::processEvents();
            if (i == 1)
                tallest = dialog.height();
            QVERIFY(i < 2 || dialog.height() == tallest);
        }

        // A save error adds its own row once and then stays the same.
        dialog.resize(opened);
        dialog.setClockState(true, CounterAccess::Granted, {}, true);
        QCoreApplication::processEvents();
        QVERIFY(dialog.height() > opened.height()
                || dialog.frameGeometry().height() >= dialog.screen()->availableGeometry().height());
        switchTabs("with a save error");

        // Reopening starts over at the same size.
        dialog.setClockState(true, CounterAccess::Granted, {}, false);
        dialog.close();
        tabs->setCurrentIndex(0);
        dialog.showAccess(f.paths);
        QCoreApplication::processEvents();
        QCOMPARE(dialog.size(), opened);

        // #406 and #407 regressions on a realistic supported CPU (both warnings
        // and the clock hint stay visible, leaving zero slack).
        {
            Fixture cpuFix;
            cpuFix.write(u"proc/cpuinfo"_s,
                         "processor\t: 0\nflags\t\t: fpu constant_tsc nonstop_tsc aperfmperf\n\n");
            cpuFix.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
            const auto energy = u"sys/class/powercap/intel-rapl:0/energy_uj"_s;
            cpuFix.write(energy, "1");
            QCOMPARE(::chmod(QFile::encodeName(cpuFix.paths.path(energy)).constData(), 0400), 0);
            cpuFix.write(u"proc/sys/kernel/perf_event_paranoid"_s, "2\n");
            PrivEnvironment env = defaultPrivEnvironment(cpuFix.paths);
            env.root = cpuFix.paths.root;

            Preferences d(nullptr);
            d.setLocalBaseForTest(3000);
            d.setPrivEnvironmentForTest(env);
            d.setClockState(false, CounterAccess::Denied, {}, false);
            d.showAccess(cpuFix.paths);
            QCoreApplication::processEvents();
            auto *dtabs = d.findChild<QTabBar *>();
            auto *dscroll = d.findChild<QScrollArea *>(u"preferencesScroll"_s);
            auto *dstate = d.findChild<QLabel *>(u"powerPolicy"_s);
            auto *dtoggle = d.findChild<QToolButton *>(u"counterToggle"_s);
            auto *dcombo = d.findChild<QComboBox *>(u"defaultInterval"_s);
            QVERIFY(dtabs && dscroll && dstate && dtoggle && dcombo);
            auto *genPage = dcombo->parentWidget()->parentWidget();
            auto *cpuPage = dtoggle->parentWidget()->parentWidget();
            const auto checkExactScroll = [&] {
                auto *active = dtabs->currentIndex() ? cpuPage : genPage;
                const auto m = d.layout()->contentsMargins();
                const int fullW = d.width() - m.left() - m.right() - 2 * dscroll->frameWidth();
                const int sbW = dscroll->verticalScrollBar()->sizeHint().width();
                const int expectedW = dscroll->verticalScrollBar()->maximum() > 0 ? fullW - sbW : fullW;
                QCOMPARE(dscroll->widget()->width(), expectedW);
                QCOMPARE(dscroll->widget()->height(), active->layout()->totalHeightForWidth(expectedW));
            };

            // #407: reopen wide, narrow on General, then switch to CPU -> no jump.
            d.resize(d.minimumWidth() + 300, d.height());
            QCoreApplication::processEvents();
            d.close();
            d.showAccess(cpuFix.paths);
            QCoreApplication::processEvents();
            d.resize(d.minimumWidth(), d.minimumHeight() + 30);
            QCoreApplication::processEvents();
            const QSize narrowed = d.size();
            dtabs->setCurrentIndex(1);
            QTRY_VERIFY(dstate->text() != u"Checking…");
            QCoreApplication::processEvents();
            QCOMPARE(d.size(), narrowed);
            checkExactScroll();

            // #407: repeated save error after user restores height must grow again,
            // and clearing temporary save error must not latch extra Details height.
            d.close();
            d.resize(d.minimumWidth(), d.height());
            d.showAccess(cpuFix.paths);
            QCoreApplication::processEvents();
            QTRY_VERIFY(dstate->text() != u"Checking…");
            QCoreApplication::processEvents();
            const int baseH = d.height();
            d.setClockState(false, CounterAccess::Denied, {}, true);
            QCoreApplication::processEvents();
            const int failH = d.height();
            QVERIFY(failH > baseH
                    || d.frameGeometry().height() >= d.screen()->availableGeometry().height());
            d.setClockState(false, CounterAccess::Denied, {}, false);
            QCoreApplication::processEvents();
            d.resize(d.width(), baseH);
            QCoreApplication::processEvents();
            d.setClockState(false, CounterAccess::Denied, {}, true);
            QCoreApplication::processEvents();
            QCOMPARE(d.height(), failH);
            checkExactScroll();
            // Clearing save error + toggling Details returns to baseH (not latched to failH).
            d.setClockState(false, CounterAccess::Denied, {}, false);
            QCoreApplication::processEvents();
            dtoggle->click();
            QCoreApplication::processEvents();
            dtoggle->click();
            QCoreApplication::processEvents();
            QCOMPARE(d.height(), baseH);
            // #407 immediate check at minimumHeight() on General on repeated save error.
            dtabs->setCurrentIndex(0);
            QCoreApplication::processEvents();
            d.setClockState(false, CounterAccess::Denied, {}, true);
            QCoreApplication::processEvents();
            d.setClockState(false, CounterAccess::Denied, {}, false);
            QCoreApplication::processEvents();
            d.resize(d.width(), 1);
            QCoreApplication::processEvents();
            d.setClockState(false, CounterAccess::Denied, {}, true);
            checkExactScroll();
            QCoreApplication::processEvents();
            checkExactScroll();
            d.setClockState(false, CounterAccess::Denied, {}, false);
            QCoreApplication::processEvents();

            // #406: live application font change must refresh the hidden tab too.
            const QFont origAppFont = QApplication::font();
            const auto restoreFont = qScopeGuard([&] {
                QApplication::setFont(origAppFont);
                QCoreApplication::processEvents();
            });
            auto bigger = origAppFont;
            bigger.setPointSize(16);
            // CPU visible (General hidden) -> font change -> switch to General.
            dtabs->setCurrentIndex(1);
            QCoreApplication::processEvents();
            QApplication::setFont(bigger);
            for (int n = 0; n < 4; ++n)
                QCoreApplication::processEvents();
            checkExactScroll();
            const QSize cpuSized = d.size();
            dtabs->setCurrentIndex(0);
            for (int n = 0; n < 4; ++n)
                QCoreApplication::processEvents();
            QCOMPARE(d.size(), cpuSized);
            checkExactScroll();
            // General visible (CPU hidden, m_stale == false) -> font change -> switch to CPU.
            QApplication::setFont(origAppFont);
            for (int n = 0; n < 4; ++n)
                QCoreApplication::processEvents();
            QApplication::setFont(bigger);
            for (int n = 0; n < 4; ++n)
                QCoreApplication::processEvents();
            checkExactScroll();
            const QSize genSized = d.size();
            dtabs->setCurrentIndex(1);
            for (int n = 0; n < 4; ++n)
                QCoreApplication::processEvents();
            QCOMPARE(d.size(), genSized);
            checkExactScroll();
        }
    }

    void preferencesSpareHeight()
    {
        Fixture f;
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        f.write(u"sys/class/powercap/intel-rapl:0/energy_uj"_s, "1");
        About::Preferences dialog(nullptr);
        dialog.showAccess(f.paths);
        dialog.findChild<QTabBar *>()->setCurrentIndex(1);
        auto *state = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        auto *toggle = dialog.findChild<QToolButton *>(u"counterToggle"_s);
        auto *scroll = dialog.findChild<QScrollArea *>(u"preferencesScroll"_s);
        const QList<QWidget *> notes{dialog.findChild<QWidget *>(u"counterWarning"_s),
                                     dialog.findChild<QWidget *>(u"powerWarning"_s)};
        QVERIFY(state && toggle && scroll && notes[0] && notes[1]);
        QTRY_VERIFY(state->text() != u"Checking…");
        QCoreApplication::processEvents();
        QTRY_VERIFY(dialog.height() >= dialog.minimumHeight());
        const QList<int> heights{notes[0]->height(), notes[1]->height()};
        dialog.resize(dialog.width(), dialog.height() + 200);
        QCoreApplication::processEvents();
        for (int i = 0; i < notes.size(); ++i)
            QCOMPARE(notes[i]->height(), heights[i]);
        // Spare space stays below the cards even with Details open.
        toggle->click();
        QCoreApplication::processEvents();
        const int area = scroll->height();
        dialog.resize(dialog.width(), dialog.height() + 60);
        QCoreApplication::processEvents();
        QVERIFY(scroll->height() > area);
        for (int i = 0; i < notes.size(); ++i)
            QCOMPARE(notes[i]->height(), heights[i]);
    }

    void preferencesLayout()
    {
        Fixture f;
        About::Preferences dialog(nullptr);
        auto *state = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        auto *toggle = dialog.findChild<QToolButton *>(u"powerToggle"_s);
        auto *scroll = dialog.findChild<QScrollArea *>(u"preferencesScroll"_s);
        QVERIFY(state && toggle && scroll);
        auto font = dialog.font();
        font.setPointSize(16);
        dialog.setFont(font);
        dialog.showAccess(f.paths);
        dialog.findChild<QTabBar *>()->setCurrentIndex(1);
        QTRY_COMPARE(state->text(), u"Not available on this CPU"_s);
        const auto fits = [&] {
            return state->width() >= state->sizeHint().width()
                && dialog.width() >= dialog.layout()->totalMinimumSize().width();
        };
        // paintEvent can consume the worker result before its queued
        // layout pass. Wait for each state's final wrapped height.
        const auto settledHeight = [&] {
            QCoreApplication::processEvents();
            QTRY_VERIFY(dialog.height() >= dialog.minimumHeight());
        };
        QTRY_VERIFY(fits());
        settledHeight();
        dialog.resize(1, dialog.height());
        QTRY_VERIFY(fits());
        settledHeight();
        const int collapsed = dialog.height();
        toggle->click();
        QTRY_VERIFY(fits());
        toggle->click();
        QTRY_COMPARE(dialog.height(), collapsed);
        dialog.close();

        for (int i = 0; i < 64; ++i) {
            const auto zone = u"sys/class/powercap/intel-rapl:%1/"_s.arg(i, 0, 16);
            f.write(zone + u"name"_s, "package-" + QByteArray::number(i));
            f.write(zone + u"energy_uj"_s, "1");
            QCOMPARE(::chmod(QFile::encodeName(f.paths.path(zone + u"energy_uj"_s)).constData(), 0444), 0);
        }
        dialog.showAccess(f.paths);
        dialog.findChild<QTabBar *>()->setCurrentIndex(1);
        QTRY_COMPARE(state->text(), u"Readable now, no rule from this app"_s);
        settledHeight();
        const int withWarning = dialog.height();
        QTRY_VERIFY(fits());
        toggle->click();
        auto *bar = scroll->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 200);
        QCOMPARE(scroll->focusPolicy(), Qt::StrongFocus);
        const int start = dialog.height();
        const int frame = dialog.frameGeometry().height() - start;
        QVERIFY(start + (frame > 0 ? frame : 50) <= dialog.screen()->availableGeometry().height());
        dialog.resize(dialog.width(), dialog.minimumHeight());
        QTRY_VERIFY(dialog.height() < start);
        // Re-enter the scroll area backwards from the fixed footer.
        dialog.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dialog));
        auto *close = dialog.findChild<QPushButton *>(u"preferencesClose"_s);
        QVERIFY(close);
        close->setFocus();
        bar->setValue(0);
        const auto inView = [&] {
            return scroll->viewport()->rect().contains(
                QRect(toggle->mapTo(scroll->viewport(), QPoint()), toggle->size()));
        };
        QVERIFY(!inView());
        QTest::keyClick(close, Qt::Key_Tab, Qt::ShiftModifier);
        QTRY_COMPARE(dialog.focusWidget(), toggle);
        QTRY_VERIFY(inView());
        bar->setValue(bar->maximum());
        QCOMPARE(bar->value(), bar->maximum());
        dialog.resize(dialog.width(), start);
        QCoreApplication::processEvents();
        const int area = scroll->viewport()->height();
        const int range = bar->maximum();
        dialog.resize(dialog.width(), start + 200);
        QTRY_VERIFY(scroll->viewport()->height() >= area + 190);
        QTRY_VERIFY(bar->maximum() < range);
        dialog.resize(dialog.width(), start + range + 100);
        QTRY_COMPARE(bar->maximum(), 0);
        QCOMPARE(scroll->focusPolicy(), Qt::NoFocus);
        dialog.resize(dialog.width(), start);
        QTRY_VERIFY(bar->maximum() > 0);
        QCOMPARE(scroll->focusPolicy(), Qt::StrongFocus);
        toggle->click();
        QTRY_COMPARE(dialog.height(), withWarning);

        // Scrollbar boundary (#396): when content overflows at narrow width
        // (with scrollbar) but just fits at full width, both height and width
        // drags must drop and restore the scrollbar cleanly in both directions.
        auto *counterToggle = dialog.findChild<QToolButton *>(u"counterToggle"_s);
        QVERIFY(counterToggle);
        counterToggle->click();
        QCoreApplication::processEvents();
        auto *cpuPage = counterToggle->parentWidget()->parentWidget();
        QVERIFY(cpuPage && cpuPage->layout());
        const int sbW = bar->sizeHint().width();
        const auto dialogMargins = dialog.layout()->contentsMargins();
        const int chromeW = dialogMargins.left() + dialogMargins.right() + 2 * scroll->frameWidth();
        const int chromeH = dialog.height() - scroll->contentsRect().height();
        int edgeDialogW = 0, edgeFullH = 0, edgeNarrowH = 0;
        for (int dw = dialog.minimumWidth() + 60; dw <= dialog.minimumWidth() + 360; dw += 10) {
            const int fw = dw - chromeW;
            const int fh = cpuPage->layout()->totalHeightForWidth(fw);
            const int nh = cpuPage->layout()->totalHeightForWidth(fw - sbW);
            if (nh > fh) {
                edgeDialogW = dw;
                edgeFullH = fh;
                edgeNarrowH = nh;
                break;
            }
        }
        QVERIFY2(edgeDialogW > 0 && edgeNarrowH > edgeFullH, "Expected a width where scrollbar changes wrapping");
        const int edgeH = chromeH + edgeFullH; // Fits at full width, overflows at narrow width.
        // Height direction: overflowing -> exact edgeH (must drop scrollbar) -> edgeH - 1 (must restore).
        dialog.resize(edgeDialogW, edgeH - 40);
        QTRY_VERIFY(bar->maximum() > 0);
        QCOMPARE(scroll->widget()->width(), edgeDialogW - chromeW - sbW);
        dialog.resize(edgeDialogW, edgeH);
        QTRY_COMPARE(bar->maximum(), 0);
        QCOMPARE(scroll->widget()->width(), edgeDialogW - chromeW);
        dialog.resize(edgeDialogW, edgeH - 1);
        QTRY_VERIFY(bar->maximum() > 0);
        QCOMPARE(scroll->widget()->width(), edgeDialogW - chromeW - sbW);
        // Width direction: narrow (overflowing) -> widen step-by-step to edgeDialogW (must drop scrollbar) -> narrow back.
        dialog.resize(dialog.minimumWidth(), edgeH);
        QTRY_VERIFY(bar->maximum() > 0);
        dialog.resize(dialog.minimumWidth() + 20, edgeH);
        QCoreApplication::processEvents();
        dialog.resize(edgeDialogW, edgeH);
        QTRY_COMPARE(bar->maximum(), 0);
        QCOMPARE(scroll->widget()->width(), edgeDialogW - chromeW);
        dialog.resize(dialog.minimumWidth(), edgeH);
        QTRY_VERIFY(bar->maximum() > 0);
        counterToggle->click();

        // Settled height after live font changes (#404): queued refit clears
        // stale page caches once child font updates have propagated.
        auto *tabs = dialog.findChild<QTabBar *>();
        auto *combo = dialog.findChild<QComboBox *>(u"defaultInterval"_s);
        QVERIFY(tabs && combo);
        tabs->setCurrentIndex(0);
        QCoreApplication::processEvents();
        auto *generalPage = combo->parentWidget()->parentWidget();
        QVERIFY(generalPage && generalPage->layout());
        for (int pt : {10, 14, 10}) {
            auto fnt = dialog.font();
            fnt.setPointSize(pt);
            dialog.setFont(fnt);
            QCoreApplication::processEvents();
            QTRY_COMPARE(scroll->widget()->height(),
                         generalPage->layout()->totalHeightForWidth(scroll->widget()->width()));
            QCOMPARE(bar->maximum(), 0);
        }

        // The minimum height is the same for any wrapping, so narrowing
        // General at its smallest height must neither grow the dialog nor
        // leave a blank scrollbar strip (#403).
        dialog.resize(dialog.minimumWidth() + 500, dialog.height());
        QCoreApplication::processEvents();
        dialog.resize(dialog.width(), 1);
        QCoreApplication::processEvents();
        const int smallest = dialog.height();
        QCOMPARE(smallest, dialog.minimumHeight());
        dialog.resize(dialog.minimumWidth(), dialog.height());
        QCoreApplication::processEvents();
        QCOMPARE(dialog.height(), smallest);
        QCOMPARE(scroll->widget()->width(), dialog.width() - chromeW - (bar->maximum() > 0 ? sbW : 0));
        QCOMPARE(scroll->widget()->height(), generalPage->layout()->totalHeightForWidth(scroll->widget()->width()));

        tabs->setCurrentIndex(1);
        QCoreApplication::processEvents();
        QCOMPARE(scroll->widget()->height(), cpuPage->layout()->totalHeightForWidth(scroll->widget()->width()));
    }

    void preferencesHiddenFontChange()
    {
        Fixture f;
        About::Preferences dialog(nullptr);
        auto *tabs = dialog.findChild<QTabBar *>();
        auto *combo = dialog.findChild<QComboBox *>(u"defaultInterval"_s);
        auto *scroll = dialog.findChild<QScrollArea *>(u"preferencesScroll"_s);
        QVERIFY(tabs && combo && scroll);
        auto *page = combo->parentWidget()->parentWidget();
        dialog.showAccess(f.paths);
        for (int pt : {8, 13, 18, 10}) {
            dialog.resize(dialog.minimumWidth() + 71, dialog.height());
            QCoreApplication::processEvents();
            dialog.close();
            QVERIFY(!dialog.isVisible());
            auto font = dialog.font();
            font.setPointSize(pt);
            dialog.setFont(font);
            dialog.showAccess(f.paths);
            QCOMPARE(tabs->currentIndex(), 0);
            // Compare after the queued fit and its layout requests have run.
            QCoreApplication::processEvents();
            QCoreApplication::processEvents();
            QCOMPARE(scroll->widget()->height(), page->layout()->totalHeightForWidth(scroll->widget()->width()));
        }

        // #406: hidden QApplication::setFont must also refresh hidden CPU metrics
        // before opening on General, so switching to CPU neither clips nor jumps.
        const QFont origAppFont = QApplication::font();
        const auto restoreFont = qScopeGuard([&] {
            QApplication::setFont(origAppFont);
            QCoreApplication::processEvents();
        });
        f.write(u"proc/cpuinfo"_s, "processor\t: 0\nflags\t\t: fpu constant_tsc nonstop_tsc aperfmperf\n\n");
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        const auto energy = u"sys/class/powercap/intel-rapl:0/energy_uj"_s;
        f.write(energy, "1");
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(energy)).constData(), 0400), 0);
        f.write(u"proc/sys/kernel/perf_event_paranoid"_s, "2\n");
        About::PrivEnvironment env = About::defaultPrivEnvironment(f.paths);
        env.root = f.paths.root;
        About::Preferences hidden(nullptr);
        hidden.setLocalBaseForTest(3000);
        hidden.setPrivEnvironmentForTest(env);
        hidden.setClockState(false, About::CounterAccess::Denied, {}, false);
        hidden.showAccess(f.paths);
        QCoreApplication::processEvents();
        hidden.close();
        auto big = origAppFont;
        big.setPointSize(16);
        QApplication::setFont(big);
        QCoreApplication::processEvents();
        hidden.showAccess(f.paths);
        for (int n = 0; n < 4; ++n)
            QCoreApplication::processEvents();
        auto *htabs = hidden.findChild<QTabBar *>();
        auto *hscroll = hidden.findChild<QScrollArea *>(u"preferencesScroll"_s);
        auto *hstate = hidden.findChild<QLabel *>(u"powerPolicy"_s);
        auto *htoggle = hidden.findChild<QToolButton *>(u"counterToggle"_s);
        QVERIFY(htabs && hscroll && hstate && htoggle);
        auto *hcpu = htoggle->parentWidget()->parentWidget();
        const QSize openedBig = hidden.size();
        htabs->setCurrentIndex(1);
        QTRY_VERIFY(hstate->text() != u"Checking…");
        for (int n = 0; n < 4; ++n)
            QCoreApplication::processEvents();
        QCOMPARE(hidden.size(), openedBig);
        QCOMPARE(hscroll->widget()->height(), hcpu->layout()->totalHeightForWidth(hscroll->widget()->width()));
    }

    void preferences()
    {
        Fixture f;
        const auto base = u"sys/class/powercap/intel-rapl:0/"_s;
        f.write(base + u"name"_s, "package-0");
        f.write(base + u"energy_uj"_s, "1");
        const auto energy = QFile::encodeName(f.paths.path(base + u"energy_uj"_s));
        QCOMPARE(::chmod(energy.constData(), 0444), 0);
        About::AboutWindow window(f.paths);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QVERIFY(!window.m_preferences);
        QVERIFY(!window.m_settingsMenu);
        auto *action = window.m_preferencesAction;
        QVERIFY(window.actions().contains(action));
        QCOMPARE(action->shortcuts(), QKeySequence::keyBindings(QKeySequence::Preferences));
        // The generic offscreen platform has no Preferences binding. Give
        // just this test a key there. Plasma supplies its own binding.
        if (action->shortcut().isEmpty())
            action->setShortcut(QKeySequence("Ctrl+,"));
        PowercapTrace trace;
        trace.path = QFile::encodeName(f.paths.path(u"sys/class/powercap"_s));
        powercapTrace = &trace;
        const auto cleanup = qScopeGuard([&] {
            trace.resume.release();
            powercapTrace = nullptr;
            QThreadPool::globalInstance()->waitForDone();
        });
        QTest::keySequence(&window, action->shortcut());
        QTRY_VERIFY(window.m_preferences);
        auto *dialog = window.m_preferences;
        QTRY_VERIFY(dialog->isVisible());
        QVERIFY(!dialog->isModal());
        auto *tabs = dialog->findChild<QTabBar *>();
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(trace.opens.load(), 0);
        action->trigger();
        QCOMPARE(trace.opens.load(), 0);
        tabs->setCurrentIndex(1);
        QVERIFY(!window.m_settingsMenu);
        QCOMPARE(dialog->windowTitle(), u"Preferences"_s);
        auto *state = dialog->findChild<QLabel *>(u"powerPolicy"_s);
        auto *details = dialog->findChild<QLabel *>(u"powerDetails"_s);
        auto *toggle = dialog->findChild<QToolButton *>(u"powerToggle"_s);
        auto *close = dialog->findChild<QPushButton *>(u"preferencesClose"_s);
        QVERIFY(state && details && toggle && close);
        QTRY_COMPARE(state->text(), u"Readable now, no rule from this app"_s);
        QCOMPARE(trace.opens.load(), 1);
        QVERIFY(!trace.onGui.load());
        QVERIFY(details->text().contains(u"intel-rapl:0&nbsp;&nbsp;0444"));
        QVERIFY(details->text().contains(u"This app can read it: yes"));
        QVERIFY(details->text().contains(u"CVE-2020-12912"));
        QVERIFY(!details->isVisible());
        QVERIFY(close->isDefault());
        QTRY_VERIFY(close->hasFocus());
        const int height = dialog->height();
        QTest::keyClick(close, Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), tabs);
        QTest::keyClick(tabs, Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), dialog->findChild<QToolButton *>(u"counterToggle"_s));
        for (int i = 0; i < 3 && QApplication::focusWidget() != toggle; ++i)
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), toggle);
        auto *accessible = QAccessible::queryAccessibleInterface(toggle);
        QVERIFY(accessible && accessible->state().collapsed);
        QTest::keyClick(toggle, Qt::Key_Space);
        QVERIFY(accessible->state().expanded);
        QTRY_VERIFY(details->isVisible());
        QVERIFY(state->toolTip().contains(u"watts") && state->toolTip().size() < 80);
        QTRY_VERIFY(dialog->height() > height);
        QTest::keyClick(toggle, Qt::Key_Space);
        QTRY_COMPARE(dialog->height(), height);
        QVERIFY(!details->isVisible());

        QCOMPARE(::chmod(energy.constData(), 0400), 0);
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.openSettingsMenu();
        auto *menu = window.m_settingsMenu;
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(menu->actions().contains(action));
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
        QTRY_COMPARE(state->text(), u"Off"_s);
        QCOMPARE(window.m_preferences, dialog);
        QCOMPARE(trace.opens.load(), 2);
        QTRY_VERIFY(dialog->isActiveWindow());
        QVERIFY(details->text().contains(u"This app can read it: yes"));
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->isVisible());

        trace.pause = true;
        action->trigger();
        QTRY_COMPARE(trace.opens.load(), 3);
        QTRY_COMPARE(state->text(), u"Checking…"_s);
        QVERIFY(state->toolTip().isEmpty());
        QTest::mouseClick(close, Qt::LeftButton);
        QVERIFY(!dialog->isVisible());
        trace.resume.release();
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QCoreApplication::processEvents();
        QCOMPARE(state->text(), u"Checking…"_s);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(trace.opens.load(), 3);
        QVERIFY(!trace.onGui.load());
        // Close while still queued, then reopen before that worker starts.
        // Only the latest request should even try to list powercap.
        auto *pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        pool->setMaxThreadCount(1);
        QSemaphore entered, release;
        const auto restorePool = qScopeGuard([&] {
            release.release();
            pool->waitForDone();
            pool->setMaxThreadCount(threads);
        });
        pool->start([&] {
            entered.release();
            release.tryAcquire(1, 5000);
        });
        QVERIFY(entered.tryAcquire(1, 5000));
        action->trigger();
        dialog->close();
        action->trigger();
        release.release();
        QVERIFY(pool->waitForDone(5000));
        QTRY_COMPARE(state->text(), u"Off"_s);
        QCOMPARE(trace.opens.load(), 4);
        window.close();
        QVERIFY(!dialog->isVisible());
    }

    void preferencesHelperCheck()
    {
        QTemporaryDir base;
        QVERIFY(base.isValid());
        const QString root = base.path() + u"/root"_s;
        const QString sibling = base.path() + u"/sibling"_s;
        QDir().mkpath(root + u"/usr/local/libexec"_s);
        QDir().mkpath(root + u"/usr/bin"_s);
        QDir().mkpath(sibling);
        const auto writeFile = [](const QString &path, mode_t mode) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
            f.close();
            QCOMPARE(::chmod(QFile::encodeName(path).constData(), mode), 0);
        };
        const QString helper = root + u"/usr/local/libexec/ptm-fixture-helper"_s;
        const QString pkexec = root + u"/usr/bin/fixture-pkexec"_s;
        writeFile(helper, 0755);
        writeFile(pkexec, 04755);
        const int rootfd = ::open(QFile::encodeName(root).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        QVERIFY(rootfd >= 0);
        const auto closeRoot = qScopeGuard([&] { ::close(rootfd); });
        const uid_t uid = ::geteuid();
        const gid_t gid = ::getegid();
        const auto runCheck = [&](std::string_view h = "/usr/local/libexec/ptm-fixture-helper",
                                  std::string_view p = "/usr/bin/fixture-pkexec",
                                  std::optional<uid_t> u = {}, std::optional<gid_t> g = {}) {
            return About::checkInstalledHelper(rootfd, h, p, u.value_or(uid), g.value_or(gid));
        };

        QVERIFY(runCheck().ok);
        // Wrong owner and wrong group.
        QVERIFY(!runCheck("/usr/local/libexec/ptm-fixture-helper", "/usr/bin/fixture-pkexec", uid + 1, gid).ok);
        QVERIFY(!runCheck("/usr/local/libexec/ptm-fixture-helper", "/usr/bin/fixture-pkexec", uid, gid + 1).ok);
        // Wrong helper modes: 0750, 0644, setuid, setgid.
        for (mode_t badMode : {mode_t(0750), mode_t(0644), mode_t(04755), mode_t(02755)}) {
            QCOMPARE(::chmod(QFile::encodeName(helper).constData(), badMode), 0);
            QVERIFY(!runCheck().ok);
        }
        QCOMPARE(::chmod(QFile::encodeName(helper).constData(), 0755), 0);
        QVERIFY(runCheck().ok);
        // Group- and world-writable parent directory.
        const auto libexecDir = QFile::encodeName(root + u"/usr/local/libexec"_s);
        for (mode_t badDir : {mode_t(0775), mode_t(0777)}) {
            QCOMPARE(::chmod(libexecDir.constData(), badDir), 0);
            QVERIFY(!runCheck().ok);
        }
        QCOMPARE(::chmod(libexecDir.constData(), 0755), 0);
        QVERIFY(runCheck().ok);
        // pkexec without set-ID bit, or missing.
        QCOMPARE(::chmod(QFile::encodeName(pkexec).constData(), 0755), 0);
        QVERIFY(!runCheck().ok);
        QVERIFY(QFile::remove(pkexec));
        QVERIFY(!runCheck().ok);
        writeFile(pkexec, 04755);
        QVERIFY(runCheck().ok);
        // Known top-level /bin -> usr/bin alias accepted; unknown symlink rejected.
        QCOMPARE(::symlink("usr/bin", QFile::encodeName(root + u"/bin"_s).constData()), 0);
        QVERIFY(runCheck("/usr/local/libexec/ptm-fixture-helper", "/bin/fixture-pkexec").ok);
        QCOMPARE(::unlink(QFile::encodeName(root + u"/bin"_s).constData()), 0);
        QCOMPARE(::symlink(QFile::encodeName(sibling).constData(), QFile::encodeName(root + u"/bin"_s).constData()), 0);
        QVERIFY(!runCheck("/usr/local/libexec/ptm-fixture-helper", "/bin/fixture-pkexec").ok);
        QCOMPARE(::unlink(QFile::encodeName(root + u"/bin"_s).constData()), 0);
        // Symlinked helper leaf and symlinked intermediate directory rejected.
        QVERIFY(QFile::remove(helper));
        writeFile(sibling + u"/helper"_s, 0755);
        QCOMPARE(::symlink(QFile::encodeName(sibling + u"/helper"_s).constData(), QFile::encodeName(helper).constData()), 0);
        QVERIFY(!runCheck().ok);
        QCOMPARE(::unlink(QFile::encodeName(helper).constData()), 0);
        QVERIFY(QDir().rmdir(root + u"/usr/local/libexec"_s));
        QCOMPARE(::symlink(QFile::encodeName(sibling).constData(), libexecDir.constData()), 0);
        writeFile(sibling + u"/ptm-fixture-helper"_s, 0755);
        QVERIFY(!runCheck().ok);
        QCOMPARE(::unlink(libexecDir.constData()), 0);
        // Missing helper.
        QDir().mkpath(root + u"/usr/local/libexec"_s);
        const auto missing = runCheck();
        QVERIFY(!missing.ok && missing.reason.contains(u"not installed"_s));
    }

    void preferencesSwitchStates()
    {
        if (::geteuid() == 0)
            QSKIP("Root bypasses mode 000 directory permissions");
        Fixture f;
        const auto resetPriv = qScopeGuard([] { About::TestPriv::resetConfig(); });
        const auto writeMode = [&](const QString &rel, const QByteArray &data, mode_t mode) {
            f.write(rel, data);
            QCOMPARE(::chmod(QFile::encodeName(f.paths.path(rel)).constData(), mode), 0);
        };
        const auto setupValidTools = [&] {
            writeMode(u"usr/local/libexec/ptm-fixture-helper"_s, "h", 0755);
            writeMode(u"usr/bin/fixture-pkexec"_s, "p", 04755);
            QDir().mkpath(f.paths.path(u"etc/udev/rules.d"_s));
            QDir().mkpath(f.paths.path(u"usr/lib/udev/rules.d"_s));
        };
        setupValidTools();
        About::TestPriv::setConfig({
            About::PrivEnvironment{f.paths.root, u"/usr/local/libexec/ptm-fixture-helper"_s,
                                   u"/usr/bin/fixture-pkexec"_s, ::geteuid(), ::getegid()},
            {}, {}
        });

        const std::string ruleId(32, 'a');
        const QByteArray validRule = QByteArray::fromStdString(About::Priv::ruleText(ruleId));
        const QString ruleRel = u"etc/udev/rules.d/90-platinum-task-manager-rapl.rules"_s;
        const QString vendorRel = u"usr/lib/udev/rules.d/90-platinum-task-manager-rapl.rules"_s;
        const QString z0Name = u"sys/class/powercap/intel-rapl:0/name"_s;
        const QString z0Energy = u"sys/class/powercap/intel-rapl:0/energy_uj"_s;
        const QString z1Name = u"sys/class/powercap/intel-rapl:1/name"_s;
        const QString z1Energy = u"sys/class/powercap/intel-rapl:1/energy_uj"_s;

        About::PrivAction launcher(nullptr);
        About::Preferences dialog(nullptr, &launcher);
        auto *state = dialog.findChild<QLabel *>(u"powerPolicy"_s);
        auto *details = dialog.findChild<QLabel *>(u"powerDetails"_s);
        auto *power = dialog.findChild<QAbstractButton *>(u"powerAction"_s);
        auto *apply = dialog.findChild<QPushButton *>(u"powerApply"_s);
        QVERIFY(state && details && power && apply);

        const auto reloadState = [&](const QString &expected) {
            dialog.showAccess(f.paths);
            dialog.findChild<QTabBar *>()->setCurrentIndex(1);
            QTRY_COMPARE(state->text(), expected);
            QCOMPARE(dialog.findChild<QWidget *>(u"powerWarning"_s)->isVisible(), expected != u"Not available on this CPU");
            QTRY_VERIFY(state->width() >= state->sizeHint().width());
        };

        // Row 10: absent + Not available on this CPU.
        reloadState(u"Not available on this CPU"_s);
        QVERIFY(!power->isVisible() && !apply->isVisible());

        // Row 9: absent + Off -> Turn On visible & enabled; Details shows template (#334).
        f.write(z0Name, "package-0\n");
        writeMode(z0Energy, "10\n", 0400);
        reloadState(u"Off"_s);
        QVERIFY(power->isVisible() && !power->isChecked() && power->isEnabled() && !apply->isVisible());
        QVERIFY(details->text().contains(u"# id=&lt;id&gt;"_s));
        QVERIFY(details->text().contains(u"SUBSYSTEM==&quot;powercap&quot;"_s));
        QVERIFY(details->text().contains(u"intended to grant package zones"_s));

        // Row 9: absent + Partly on -> Turn On visible & enabled.
        f.write(z1Name, "package-1\n");
        writeMode(z1Energy, "20\n", 0444);
        reloadState(u"Partly on"_s);
        QVERIFY(power->isVisible() && !power->isChecked() && power->isEnabled() && !apply->isVisible());

        // Row 8: absent + On -> Readable now, no rule from this app, no buttons.
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(z0Energy)).constData(), 0444), 0);
        reloadState(u"Readable now, no rule from this app"_s);
        QVERIFY(power->isVisible() && power->isChecked() && !power->isEnabled() && !apply->isVisible());
        QVERIFY(details->text().contains(u"until the next restart"_s));

        // Row 4: intact + On -> Turn Off only; Details explains Turn Off live effect + installed rule (#334).
        writeMode(ruleRel, validRule, 0644);
        reloadState(u"On"_s);
        QVERIFY(power->isVisible() && power->isChecked() && power->isEnabled() && !apply->isVisible());
        QVERIFY(details->text().contains(u"live permissions on already-present files are left unchanged"_s));
        QVERIFY(details->text().contains(QString::fromStdString(ruleId)));
        QVERIFY(!details->text().contains(u"Turn On grants"_s));

        // Row 6: intact + Partly on -> both buttons enabled; Details explains both actions + installed rule.
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(z0Energy)).constData(), 0400), 0);
        reloadState(u"Rule installed · Partly on now"_s);
        QVERIFY(power->isVisible() && power->isChecked() && power->isEnabled() && apply->isVisible() && apply->isEnabled());
        QVERIFY(details->text().contains(u"Turn On grants"_s));
        QVERIFY(details->text().contains(u"Turn Off removes"_s));
        QVERIFY(details->text().contains(QString::fromStdString(ruleId)));

        // Row 5: intact + Off -> both buttons enabled.
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(z1Energy)).constData(), 0400), 0);
        reloadState(u"Rule installed · Off now"_s);
        QVERIFY(power->isVisible() && power->isChecked() && power->isEnabled() && apply->isVisible() && apply->isEnabled());

        // Helper check gate disables BOTH Turn On and Turn Off on Row 5.
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(u"usr/local/libexec/ptm-fixture-helper"_s)).constData(), 0644), 0);
        reloadState(u"Rule installed · Off now"_s);
        QVERIFY(power->isVisible() && !power->isEnabled());
        QVERIFY(apply->isVisible() && !apply->isEnabled());
        QVERIFY(details->text().contains(u"not installed safely"_s));
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(u"usr/local/libexec/ptm-fixture-helper"_s)).constData(), 0755), 0);

        // Row 3: Name conflict with our intact rule -> neither button, Details names both paths.
        writeMode(vendorRel, "vendor rule\n", 0644);
        reloadState(u"Name conflict"_s);
        QVERIFY(!power->isVisible() && !apply->isVisible());
        QVERIFY(details->text().contains(u"/usr/lib/udev/rules.d/90-platinum-task-manager-rapl.rules"_s));
        QVERIFY(details->text().contains(u"is installed"_s));
        // Name conflict without our rule installed.
        QVERIFY(QFile::remove(f.paths.path(ruleRel)));
        reloadState(u"Name conflict"_s);
        QVERIFY(!power->isVisible() && !apply->isVisible());
        QVERIFY(details->text().contains(u"is not installed"_s));
        QVERIFY(QFile::remove(f.paths.path(vendorRel)));

        // Row 2: Changed outside this app -> neither button, Details names path.
        writeMode(ruleRel, "edited\n", 0644);
        reloadState(u"Changed outside this app"_s);
        QVERIFY(!power->isVisible() && !apply->isVisible());
        QVERIFY(details->text().contains(u"/etc/udev/rules.d/90-platinum-task-manager-rapl.rules"_s));

        // Row 1: Unknown (unreadable loader directory) -> neither button.
        writeMode(ruleRel, validRule, 0644);
        const auto vendorDir = QFile::encodeName(f.paths.path(u"usr/lib/udev/rules.d"_s));
        QCOMPARE(::chmod(vendorDir.constData(), 0000), 0);
        const auto restoreVendorDir = qScopeGuard([&] { ::chmod(vendorDir.constData(), 0755); });
        reloadState(u"Unknown"_s);
        QVERIFY(!power->isVisible() && !apply->isVisible());
        QCOMPARE(::chmod(vendorDir.constData(), 0755), 0);

        // Row 7: intact + Not available on this CPU -> Turn Off enabled.
        QDir(f.paths.path(u"sys/class/powercap"_s)).removeRecursively();
        reloadState(u"Not available on this CPU, this app's rule installed"_s);
        QVERIFY(power->isVisible() && power->isChecked() && power->isEnabled() && !apply->isVisible());

        // Row 7: intact + Unknown powercap -> Turn Off enabled.
        QDir().mkpath(f.paths.path(u"sys/class/powercap"_s));
        const auto pcDir = QFile::encodeName(f.paths.path(u"sys/class/powercap"_s));
        QCOMPARE(::chmod(pcDir.constData(), 0000), 0);
        const auto restorePcDir = qScopeGuard([&] { ::chmod(pcDir.constData(), 0755); });
        reloadState(u"Unknown, this app's rule installed"_s);
        QVERIFY(power->isVisible() && power->isChecked() && power->isEnabled() && !apply->isVisible());

        // Row 10: absent + Unknown powercap -> no buttons.
        QVERIFY(QFile::remove(f.paths.path(ruleRel)));
        reloadState(u"Unknown"_s);
        QVERIFY(!power->isVisible() && !apply->isVisible());
        QCOMPARE(::chmod(pcDir.constData(), 0755), 0);

        // Gate: missing /etc/udev/rules.d disables Turn On on Row 9.
        f.write(z0Name, "package-0\n");
        writeMode(z0Energy, "10\n", 0400);
        QDir(f.paths.path(u"etc/udev/rules.d"_s)).removeRecursively();
        reloadState(u"Off"_s);
        QVERIFY(power->isVisible() && !power->isEnabled());
        QVERIFY(details->text().contains(u"/etc/udev/rules.d"_s));
        QDir().mkpath(f.paths.path(u"etc/udev/rules.d"_s));

        // Gate: more than 64 zones disables Turn On on Row 9.
        for (int i = 1; i < 65; ++i) {
            const auto zone = u"sys/class/powercap/intel-rapl:%1/"_s.arg(i, 0, 16);
            f.write(zone + u"name"_s, "package-" + QByteArray::number(i));
            writeMode(zone + u"energy_uj"_s, "1\n", 0400);
        }
        reloadState(u"Off"_s);
        QVERIFY(power->isVisible() && !power->isEnabled());
        QVERIFY(details->text().contains(u"64"_s));
        writeMode(ruleRel, validRule, 0644);
        reloadState(u"Rule installed · Off now"_s);
        QVERIFY(power->isEnabled() && power->isChecked() && apply->isVisible() && !apply->isEnabled());
        QCOMPARE(::chmod(QFile::encodeName(f.paths.path(z0Energy)).constData(), 0444), 0);
        reloadState(u"Rule installed · Partly on now"_s);
        QVERIFY(power->isEnabled() && power->isChecked() && apply->isVisible() && !apply->isEnabled());
        QVERIFY(QFile::remove(f.paths.path(ruleRel)));
        reloadState(u"Partly on"_s);
        QVERIFY(!power->isEnabled() && !power->isChecked() && !apply->isVisible());
        dialog.close();
    }

    void preferencesSwitchActions()
    {
        Fixture f;
        const auto fakePkexec = QCoreApplication::applicationDirPath() + u"/fake-pkexec"_s;
        QVERIFY2(QFileInfo::exists(fakePkexec), qPrintable(fakePkexec));
        const auto writeMode = [&](const QString &rel, const QByteArray &data, mode_t mode) {
            f.write(rel, data);
            QCOMPARE(::chmod(QFile::encodeName(f.paths.path(rel)).constData(), mode), 0);
        };
        writeMode(u"usr/local/libexec/ptm-fixture-helper"_s, "h", 0755);
        writeMode(u"usr/bin/fixture-pkexec"_s, "p", 04755);
        QDir().mkpath(f.paths.path(u"etc/udev/rules.d"_s));
        QDir().mkpath(f.paths.path(u"usr/lib/udev/rules.d"_s));
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        writeMode(u"sys/class/powercap/intel-rapl:0/energy_uj"_s, "10\n", 0400);

        const QString logPath = f.paths.root + u"/fake-pkexec.log"_s;
        const QString readyPath = f.paths.root + u"/fake-pkexec.ready"_s;
        const QString waitPath = f.paths.root + u"/fake-pkexec.wait"_s;
        const auto cleanupEnv = qScopeGuard([&] {
            About::TestPriv::resetConfig();
            qunsetenv("PTM_FAKE_PKEXEC_MODE");
            qunsetenv("PTM_FAKE_PKEXEC_LOG");
            qunsetenv("PTM_FAKE_PKEXEC_READY");
            qunsetenv("PTM_FAKE_PKEXEC_WAIT");
            qunsetenv("PTM_FAKE_PKEXEC_DONE_FILE");
        });
        About::TestPriv::setConfig({
            About::PrivEnvironment{f.paths.root, u"/usr/local/libexec/ptm-fixture-helper"_s,
                                   u"/usr/bin/fixture-pkexec"_s, ::geteuid(), ::getegid()},
            fakePkexec, f.paths.root + u"/fixture-helper"_s
        });
        qputenv("PTM_FAKE_PKEXEC_LOG", QFile::encodeName(logPath));

        About::AboutWindow window(f.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.m_preferencesAction->trigger();
        QTRY_VERIFY(window.m_preferences && window.m_preferences->isVisible());
        auto *dialog = window.m_preferences;
        dialog->findChild<QTabBar *>()->setCurrentIndex(1);
        auto *state = dialog->findChild<QLabel *>(u"powerPolicy"_s);
        auto *message = dialog->findChild<QLabel *>(u"powerMessage"_s);
        auto *turnOn = dialog->findChild<QAbstractButton *>(u"powerAction"_s);
        auto *turnOff = turnOn;
        QVERIFY(state && message && turnOn && turnOff && window.m_privAction);
        QTRY_COMPARE(state->text(), u"Off"_s);
        QVERIFY(turnOn->isVisible() && turnOn->isEnabled());

        const auto runMode = [&](const char *mode, QAbstractButton *button, const QString &expectedMsg, bool expectRefresh) {
            window.m_resetPowerOnNextSample = false;
            qputenv("PTM_FAKE_PKEXEC_MODE", mode);
            QSignalSpy spy(window.m_privAction, &About::PrivAction::finished);
            const bool before = button->isChecked();
            button->click();
            QCOMPARE(button->isChecked(), before);
            QVERIFY(!button->isEnabled());
            QTRY_COMPARE(spy.count(), 1);
            QTRY_COMPARE(message->text(), expectedMsg);
            QCOMPARE(message->isVisible(), !expectedMsg.isEmpty());
            QCOMPARE(window.m_resetPowerOnNextSample, expectRefresh);
            QTRY_VERIFY(button->isEnabled());
        };

        // Every certain and uncertain outcome case on Turn On (fake-pkexec round-trips argv through parseHelperArgs!).
        runMode("dismissed", turnOn, QString(), false);
        runMode("not-authorized", turnOn, u"Couldn't get permission"_s, false);
        runMode("preflight", turnOn, u"Couldn't start the change"_s, false);
        runMode("status4", turnOn, u"Nothing changed. Check the state and try again."_s, false);
        runMode("status6", turnOn, u"Partly done, check the state below"_s, true);
        runMode("status0-with-stderr", turnOn, u"CPU power is now on."_s, true);
        for (const char *uncertain : {"uncertain-no-markers", "uncertain-wrong-nonce",
                                      "uncertain-mismatch-code", "uncertain-extra-line",
                                      "uncertain-crash", "uncertain-stdout-overflow",
                                      "uncertain-stderr-overflow"}) {
            runMode(uncertain, turnOn, u"Unknown, check before trying again"_s, true);
        }

        // Verify distinct nonces and exact argv structure logged by fake-pkexec.
        QFile logFile(logPath);
        QVERIFY(logFile.open(QIODevice::ReadOnly));
        const auto lines = QString::fromUtf8(logFile.readAll()).split(u'\n', Qt::SkipEmptyParts);
        QVERIFY(lines.size() >= 13);
        const auto firstArgs = lines.at(0).split(u'\t');
        const auto secondArgs = lines.at(1).split(u'\t');
        QCOMPARE(firstArgs.at(0), u"--disable-internal-agent"_s);
        QCOMPARE(firstArgs.at(2), u"1"_s);
        QCOMPARE(firstArgs.at(3), u"rapl-on"_s);
        QCOMPARE(firstArgs.at(5), u"absent"_s);
        QVERIFY(firstArgs.at(6).startsWith(u"intel-rapl:0@"_s));
        QVERIFY(firstArgs.at(6).endsWith(u"=0400"_s));
        QVERIFY(firstArgs.at(4) != secondArgs.at(4)); // Fresh nonce per click.

        // Refresh gate & stale-display check (#332, #339, #341): hold the post-action
        // worker, mutate the fixture from the fixture owner at the ready/wait barrier
        // (works under any TMPDIR), force a repaint while held, and verify Checking…
        // (never stale Off/Details) plus disabled buttons and zero duplicate launches.
        const auto logLineCount = [&] {
            QFile lf(logPath);
            if (!lf.open(QIODevice::ReadOnly))
                return qsizetype(-1);
            return QString::fromUtf8(lf.readAll()).split(u'\n', Qt::SkipEmptyParts).size();
        };
        auto *details = dialog->findChild<QLabel *>(u"powerDetails"_s);
        auto *toggle = dialog->findChild<QToolButton *>(u"powerToggle"_s);
        QVERIFY(details && toggle);
        toggle->click();
        QVERIFY(toggle->isChecked());
        QVERIFY(details->text().contains(u"Turn On installs"_s));

        const auto energyPath = f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s);
        const auto countBeforeGate = logLineCount();
        QFile::remove(readyPath);
        QFile::remove(waitPath);
        qputenv("PTM_FAKE_PKEXEC_MODE", "status0");
        qputenv("PTM_FAKE_PKEXEC_READY", QFile::encodeName(readyPath));
        qputenv("PTM_FAKE_PKEXEC_WAIT", QFile::encodeName(waitPath));
        PowercapTrace refreshTrace;
        refreshTrace.path = QFile::encodeName(f.paths.path(u"sys/class/powercap"_s));
        refreshTrace.pause = true;
        powercapTrace = &refreshTrace;
        const auto releaseTrace = qScopeGuard([&] {
            refreshTrace.resume.release();
            powercapTrace = nullptr;
            QThreadPool::globalInstance()->waitForDone();
        });
        QSignalSpy gateSpy(window.m_privAction, &About::PrivAction::finished);
        turnOn->click();
        QTRY_VERIFY(QFileInfo::exists(readyPath));
        QCOMPARE(::chmod(QFile::encodeName(energyPath).constData(), 0444), 0);
        {
            QFile release(waitPath);
            QVERIFY(release.open(QIODevice::WriteOnly));
        }
        QTRY_COMPARE(gateSpy.count(), 1);
        QTRY_VERIFY(refreshTrace.opens.load() >= 1);
        // Force a real paint while the refresh worker is paused (#339).
        (void)dialog->grab();
        QCOMPARE(message->text(), u"CPU power is now on."_s);
        QCOMPARE(state->text(), u"Checking…"_s);
        QCOMPARE(details->text(), u"Checking…"_s);
        QVERIFY(state->toolTip().isEmpty());
        QVERIFY(!turnOn->isEnabled() && !turnOff->isEnabled());
        // Immediate re-click while refreshing must not start a second launch (#332).
        turnOn->click();
        refreshTrace.resume.release();
        QTRY_COMPARE(state->text(), u"Readable now, no rule from this app"_s);
        QVERIFY(details->text().contains(u"until the next restart"_s));
        QVERIFY(turnOn->isVisible() && turnOn->isChecked() && !turnOn->isEnabled());
        QCOMPARE(logLineCount(), countBeforeGate + 1);
        qunsetenv("PTM_FAKE_PKEXEC_READY");
        qunsetenv("PTM_FAKE_PKEXEC_WAIT");
        toggle->click();
        powercapTrace = nullptr;

        // Turn Off with intact rule: exact versioned argv, restart message, privilegesChanged().
        const std::string ruleId(32, 'b');
        writeMode(u"etc/udev/rules.d/90-platinum-task-manager-rapl.rules"_s,
                  QByteArray::fromStdString(About::Priv::ruleText(ruleId)), 0644);
        QCOMPARE(::chmod(QFile::encodeName(energyPath).constData(), 0444), 0);
        dialog->showAccess(f.paths);
        QTRY_COMPARE(state->text(), u"On"_s);
        QVERIFY(turnOff->isVisible() && turnOff->isEnabled());
        runMode("status0", turnOff,
                u"This app's rule was removed. Other rules may still allow access until the next restart."_s, true);
        QVERIFY(logFile.seek(0));
        const auto offLine = QString::fromUtf8(logFile.readAll()).split(u'\n', Qt::SkipEmptyParts).last().split(u'\t');
        QCOMPARE(offLine.size(), 6);
        QCOMPARE(offLine.at(2), u"1"_s);
        QCOMPARE(offLine.at(3), u"rapl-off"_s);
        QCOMPARE(offLine.at(5), u"intact:"_s + QString::fromStdString(ruleId));

        // A result on the other tab is discoverable without stealing focus.
        auto *tabs = dialog->findChild<QTabBar *>();
        tabs->setCurrentIndex(0);
        const auto generalSize = dialog->size();
        dialog->handleActionFinished(About::Priv::Action::Off, About::Priv::Outcome::Status6, {});
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(dialog->size(), generalSize);
        QVERIFY(!tabs->tabToolTip(1).isEmpty());
        auto *accessibleTabs = QAccessible::queryAccessibleInterface(tabs);
        QVERIFY(accessibleTabs && accessibleTabs->child(1));
        QCOMPARE(accessibleTabs->child(1)->text(QAccessible::Description), tabs->tabToolTip(1));
        tabs->setCurrentIndex(1);
        QVERIFY(tabs->tabToolTip(1).isEmpty());
        QTRY_COMPARE(state->text(), u"On"_s);
        QVERIFY(message->isVisible());

        // Lifetime (#305, #333): closing Preferences while running keeps the action alive and
        // preserves an unseen outcome until reopened beside a fresh snapshot.
        struct HiddenOutcomeCase {
            const char *mode;
            QString expectedMessage;
            bool expectRefresh;
        };
        const HiddenOutcomeCase hiddenCases[] = {
            {"status6", u"Partly done, check the state below"_s, true},
            {"uncertain-no-markers", u"Unknown, check before trying again"_s, true},
            {"not-authorized", u"Couldn't get permission"_s, false},
            {"status0", u"This app's rule was removed. Other rules may still allow access until the next restart."_s, true},
            {"dismissed", QString(), false},
        };
        for (const auto &hc : hiddenCases) {
            dialog->showAccess(f.paths);
            QTRY_COMPARE(state->text(), u"On"_s);
            QTRY_VERIFY(turnOff->isVisible() && turnOff->isEnabled());
            QFile::remove(readyPath);
            QFile::remove(waitPath);
            qputenv("PTM_FAKE_PKEXEC_MODE", hc.mode);
            qputenv("PTM_FAKE_PKEXEC_READY", QFile::encodeName(readyPath));
            qputenv("PTM_FAKE_PKEXEC_WAIT", QFile::encodeName(waitPath));
            window.m_resetPowerOnNextSample = false;
            QSignalSpy finishedSpy(window.m_privAction, &About::PrivAction::finished);
            turnOff->click();
            QTRY_VERIFY(QFileInfo::exists(readyPath));
            QVERIFY(window.m_privAction->isRunning());
            dialog->close();
            QVERIFY(!dialog->isVisible());
            QVERIFY(window.m_privAction->isRunning());
            QCOMPARE(finishedSpy.count(), 0);
            {
                QFile release(waitPath);
                QVERIFY(release.open(QIODevice::WriteOnly));
            }
            QTRY_COMPARE(finishedSpy.count(), 1);
            QVERIFY(!window.m_privAction->isRunning());
            QCOMPARE(window.m_resetPowerOnNextSample, hc.expectRefresh);
            // Reopen: unseen outcome is shown beside a fresh snapshot.
            dialog->showAccess(f.paths);
            QTRY_COMPARE(state->text(), u"On"_s);
            QTRY_VERIFY(turnOff->isEnabled());
            QCOMPARE(message->text(), hc.expectedMessage);
            QCOMPARE(message->isVisible(), !hc.expectedMessage.isEmpty());
            // A second close and reopen clears the already-seen outcome.
            dialog->close();
            dialog->showAccess(f.paths);
            QTRY_COMPARE(state->text(), u"On"_s);
            QCOMPARE(message->text(), QString());
            QVERIFY(!message->isVisible());
        }

        // Real event-loop termination (#305, #331): Quit and last-window close both exit
        // QApplication::exec() cleanly after fake-pkexec completes (both success and failure).
        const auto quitProbe = QCoreApplication::applicationDirPath() + u"/privaction-quit-probe"_s;
        QVERIFY2(QFileInfo::exists(quitProbe), qPrintable(quitProbe));
        for (const auto &[trigger, fakeMode] : std::initializer_list<std::pair<QString, QString>>{
                 {u"quit"_s, u"status0"_s},
                 {u"close"_s, u"status0"_s},
                 {u"quit"_s, u"status4"_s},
                 {u"close"_s, u"uncertain-no-markers"_s}}) {
            QProcess probe;
            probe.start(quitProbe, {trigger, fakeMode, f.paths.root, u"-platform"_s, u"offscreen"_s});
            QVERIFY(probe.waitForStarted());
            QVERIFY2(probe.waitForFinished(10000), qPrintable(trigger + u"/"_s + fakeMode));
            const auto probeOut = probe.readAllStandardOutput() + probe.readAllStandardError();
            QVERIFY2(probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0,
                     qPrintable(u"%1/%2 rc=%3 %4"_s.arg(trigger, fakeMode).arg(probe.exitCode()).arg(QString::fromUtf8(probeOut))));
        }

        // Notification expiry & cleanup (#340): real D-Bus Notify must use finite
        // expiry (never 0) and send CloseNotification when the action finishes.
        {
            // A separate connection allows delayed replies even within the same process.
            const auto connection = u"ptm-test-notifications"_s;
            auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection);
            const auto disconnect = qScopeGuard([&] { QDBusConnection::disconnectFromBus(connection); });
            QVERIFY(bus.isConnected());
            MockNotifications mock;
            QVERIFY(bus.registerService(u"org.freedesktop.Notifications"_s));
            QVERIFY(bus.registerObject(u"/org/freedesktop/Notifications"_s, &mock, QDBusConnection::ExportAllSlots));
            const auto unregisterMock = qScopeGuard([&] {
                bus.unregisterObject(u"/org/freedesktop/Notifications"_s);
                bus.unregisterService(u"org.freedesktop.Notifications"_s);
            });
            window.m_privAction->setNotifyHookForTest({});
            int quitCalls = 0;
            window.m_quitForTest = [&] { ++quitCalls; };
            window.show();
            window.m_preferencesAction->trigger();
            QTRY_COMPARE(state->text(), u"On"_s);
            QTRY_VERIFY(turnOff->isEnabled());
            QFile::remove(readyPath);
            QFile::remove(waitPath);
            qputenv("PTM_FAKE_PKEXEC_MODE", "status0");
            qputenv("PTM_FAKE_PKEXEC_READY", QFile::encodeName(readyPath));
            qputenv("PTM_FAKE_PKEXEC_WAIT", QFile::encodeName(waitPath));
            QSignalSpy spy(window.m_privAction, &About::PrivAction::finished);
            turnOff->click();
            QTRY_VERIFY(QFileInfo::exists(readyPath));
            window.quit();
            QTRY_COMPARE(mock.bodies.size(), 1);
            QCOMPARE(mock.bodies.at(0), u"Finishing a system change…"_s);
            QVERIFY2(mock.timeouts.at(0) > 0 && mock.timeouts.at(0) <= 10000,
                     qPrintable(QString::number(mock.timeouts.at(0))));

            // #342: let the 3.5 s renewal fall due before the server gives us
            // an ID. There must be only one creation, then a replacement.
            QTest::qWait(4000);
            QCOMPARE(mock.replacements, QList<quint32>{0});
            mock.holdNext = true;
            QVERIFY(bus.send(mock.heldReply));
            QTRY_COMPARE_WITH_TIMEOUT(mock.replacements, (QList<quint32>{0, 41}), 1500);
            QCOMPARE(mock.timeouts.at(1), mock.timeouts.at(0));

            // Reactivate during renewal. The old ID was already closed when
            // the window reappeared, even if the reply arrives after Quit.
            window.show();
            QTRY_COMPARE(mock.closedIds, QList<quint32>{41});
            window.quit();
            mock.holdNext = true;
            QVERIFY(bus.send(mock.heldReply));
            QTRY_COMPARE(mock.replacements, (QList<quint32>{0, 41, 0}));

            // Reactivate during creation too. Close the late ID and create
            // a fresh notification for the latest deferred quit.
            window.show();
            window.quit();
            QVERIFY(bus.send(mock.heldReply));
            QTRY_COMPARE(mock.closedIds, (QList<quint32>{41, 42}));
            QTRY_COMPARE(mock.replacements, (QList<quint32>{0, 41, 0, 0}));
            {
                QFile release(waitPath);
                QVERIFY(release.open(QIODevice::WriteOnly));
            }
            QTRY_COMPARE(spy.count(), 1);
            QTRY_COMPARE(quitCalls, 1);
            QTRY_COMPARE(mock.closedIds, (QList<quint32>{41, 42, 43}));
        }

        // In-process reactivation check: showing the window cancels deferred quit.
        {
            QStringList notifications;
            window.m_privAction->setNotifyHookForTest([&](const QString &text) { notifications.append(text); });
            int quitCalls = 0;
            window.m_quitForTest = [&] { ++quitCalls; };
            window.show();
            window.m_preferencesAction->trigger();
            QTRY_COMPARE(state->text(), u"On"_s);
            QTRY_VERIFY(turnOff->isEnabled());
            QFile::remove(readyPath);
            QFile::remove(waitPath);
            qputenv("PTM_FAKE_PKEXEC_MODE", "status0");
            QSignalSpy spy(window.m_privAction, &About::PrivAction::finished);
            turnOff->click();
            QTRY_VERIFY(QFileInfo::exists(readyPath));
            window.quit();
            QVERIFY(!window.isVisible());
            QCOMPARE(notifications, QStringList{u"Finishing a system change…"_s});
            window.show();
            {
                QFile release(waitPath);
                QVERIFY(release.open(QIODevice::WriteOnly));
            }
            QTRY_COMPARE(spy.count(), 1);
            QCoreApplication::processEvents();
            QCOMPARE(quitCalls, 0);
        }
        window.m_quitForTest = {};
        window.m_privAction->setNotifyHookForTest({});
        window.close();
    }

    void cpuPrivilegesChanged()
    {
        if (::geteuid() == 0)
            QSKIP("Root can open mode 000 files");
        using Page = Window::Page;
        using Interval = Window::CpuInterval;
        Fixture f;
        f.hybridCpu();
        f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
        const auto path = u"sys/class/powercap/intel-rapl:0/energy_uj"_s;
        f.write(path, "1000000\n");
        const auto access = [&](bool allow) {
            return ::chmod(QFile::encodeName(f.paths.path(path)).constData(), allow ? 0444 : 0000) == 0;
        };
        QVERIFY(access(false));
        CpuClockTrace clockTrace;
        std::atomic_bool gate = false;
        QSemaphore entered, unblock;
        Window w(f.paths);
        stopWhenHidden(w);
        w.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        const auto release = qScopeGuard([&] { unblock.release(); });
        w.m_timer->disconnect(&w);
        w.show();
        QTRY_VERIFY(w.m_machine && !w.m_refreshActive && w.m_samplingCadence);
        auto *pool = QThreadPool::globalInstance();
        pool->start([&, machine = *w.m_machine] {
            w.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, machine, [&] {
                if (gate.exchange(false)) {
                    entered.release();
                    unblock.acquire();
                }
                return clockTrace.read();
            }, About::CpuCollector::FixtureFiles::KeepOpen);
        });
        pool->waitForDone();
        w.selectPage(Page::Cpu);
        settleSamples(w);
        QLabel *power = nullptr;
        for (auto *label : w.m_cpuPage->findChildren<QLabel *>()) {
            if (label->accessibleName() == u"Power"_s)
                power = label;
        }
        QVERIFY(power && power->isHidden());
        const auto hideTip = qScopeGuard([] { QToolTip::hideText(); });
        for (bool grant : {true, false, true}) {
            if (!grant) {
                const auto pos = textCenter(power);
                QHelpEvent hover(QEvent::ToolTip, pos, power->mapToGlobal(pos));
                QApplication::sendEvent(power, &hover);
                QVERIFY(QToolTip::isVisible());
            }
            // Hold delivery after the worker has finished reading the old state.
            f.write(u"proc/stat"_s, "cpu 4 0 0 20\ncpu0 2 0 0 10\ncpu1 2 0 0 10\nintr 0\n");
            w.refresh();
            w.m_watcher.waitForFinished();
            const auto old = w.m_watcher.result();
            QVERIFY(old.cpu && old.cpu->power);
            QCOMPARE(old.cpu->power->reason, grant ? About::CpuPowerReason::Access : About::CpuPowerReason::None);
            QVERIFY(access(grant));
            w.privilegesChanged();
            QVERIFY(old.task.stop.stop_requested());
            QVERIFY(w.m_immediateSamplePending);
            QCoreApplication::sendPostedEvents(&w.m_watcher);
            // The old result cannot publish watts before the replacement seed.
            QCOMPARE(power->isVisible(), !grant);
            if (!grant)
                QCOMPARE(power->text(), u"—"_s);
            QVERIFY(w.m_refreshActive);
            w.m_watcher.waitForFinished();
            const auto seed = w.m_watcher.result();
            QVERIFY(seed.seeded && seed.task.resetPower);
            settleSamples(w);
            QCOMPARE(power->isVisible(), grant);
            if (grant)
                QCOMPARE(power->text(), u"—"_s);
            else
                QTRY_VERIFY(!QToolTip::isVisible());
            QVERIFY(w.m_cpuHistory.isEmpty());
        }

        // Regular points on both sides of a request: the seed adds no point,
        // breaks no line and shows no watts from the old baseline (#321).
        quint64 ticks = 1000;
        const auto regular = [&] {
            ticks += 100;
            f.write(u"proc/stat"_s, u"cpu %1 0 0 %1\ncpu0 %2 0 0 %2\ncpu1 %2 0 0 %2\nintr 0\n"_s
                                        .arg(2 * ticks).arg(ticks).toLatin1());
            w.refresh();
            settleSamples(w);
        };
        regular();
        regular();
        regular();
        const int points = w.m_cpuHistory.size();
        QVERIFY(points >= 2);
        QVERIFY(power->isVisible());
        w.privilegesChanged();
        settleSamples(w);
        QCOMPARE(w.m_cpuHistory.size(), points);
        QVERIFY(power->isVisible());
        QCOMPARE(power->text(), u"—"_s);
        regular();
        QCOMPARE(w.m_cpuHistory.size(), points + 1);
        QVERIFY(!w.m_cpuHistory.last().breakBefore);
        QVERIFY(w.m_cpuHistory.last().p.has_value());

        // Also interrupt a running worker, before it can finish its reads.
        gate = true;
        w.refresh();
        QVERIFY(entered.tryAcquire(1, 2000));
        QVERIFY(access(false));
        w.privilegesChanged();
        QVERIFY(w.m_stop.stop_requested() && w.m_immediateSamplePending);
        unblock.release();
        settleSamples(w);
        QVERIFY(power->isHidden() && w.m_cpuHistory.size() == points + 1);
        QVERIFY(access(true));
        w.privilegesChanged();
        settleSamples(w);
        QVERIFY(power->isVisible());

        w.selectPage(Page::Applications);
        settleSamples(w);
        QVERIFY(access(false));
        w.privilegesChanged();
        QVERIFY(!w.m_refreshActive && !w.m_immediateSamplePending && w.m_resetPowerOnNextSample);
        w.selectPage(Page::Cpu);
        settleSamples(w);
        QVERIFY(power->isHidden());
        w.setCpuInterval(Interval::Paused);
        settleSamples(w);
        QVERIFY(access(true));
        w.privilegesChanged();
        QVERIFY(!w.m_refreshActive && !w.m_immediateSamplePending && w.m_resetPowerOnNextSample);
        QVERIFY(power->isHidden());
        w.setCpuInterval(Interval::OneSecond);
        settleSamples(w);
        QVERIFY(power->isVisible());
        QCOMPARE(power->text(), u"—"_s);
        w.hide();
        QVERIFY(access(false));
        w.privilegesChanged();
        QVERIFY(!w.m_refreshActive && w.m_resetPowerOnNextSample);
        w.show();
        QTRY_VERIFY(w.m_samplingCadence && !w.m_refreshActive && power->isHidden());
    }

    void cpuPowerAcrossVisits()
    {
        using Window = About::AboutWindow;
        using Interval = Window::CpuInterval;
        Fixture f;
        f.write(u"proc/stat"_s, "cpu 1 0 0 9\ncpu0 1 0 0 9\nintr 0\n");
        Window w(f.paths);
        w.show();
        const auto settled = [&] { return !w.m_refreshActive && !w.m_immediateSamplePending; };
        QTRY_VERIFY(settled());
        w.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(settled());
        const auto labels = w.m_cpuPage->findChildren<QLabel *>();
        const auto power = std::ranges::find_if(labels, [](QLabel *label) {
            return label->accessibleName() == u"Power"_s;
        });
        QVERIFY(power != labels.end());
        for (bool present : {false, true}) {
            if (present) {
                f.write(u"sys/class/powercap/intel-rapl:0/name"_s, "package-0\n");
                f.write(u"sys/class/powercap/intel-rapl:0/energy_uj"_s, "1000000\n");
                w.selectPage(Window::Page::Applications);
                QTRY_VERIFY(settled());
                w.selectPage(Window::Page::Cpu);
                QTRY_VERIFY(settled());
            }
            QCOMPARE((*power)->isVisible(), present);
            w.setCpuInterval(Interval::Paused);
            QTRY_VERIFY(settled());
            QCOMPARE((*power)->isVisible(), present);
            w.selectPage(Window::Page::Applications);
            QTRY_VERIFY(settled());
            w.selectPage(Window::Page::Cpu);
            QTRY_VERIFY(settled());
            QCOMPARE((*power)->isVisible(), present);
            w.setCpuInterval(Interval::OneSecond);
            QCOMPARE((*power)->isVisible(), present);
            QTRY_VERIFY(settled());
            QCOMPARE((*power)->isVisible(), present);
            if (present)
                QCOMPARE((*power)->text(), u"—"_s);
        }
    }

    void cpuPagePausesApplications()
    {
        const QLocale previous;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previous); });
        QLocale::setDefault(QLocale::c());
        Fixture f;
        const auto stat = [&](int user, int idle) {
            const QByteArray ticks = QByteArray::number(user) + " 0 0 " + QByteArray::number(idle) + " 0 0 0 0 0 0\n";
            f.write(u"proc/stat"_s, "cpu " + ticks + "cpu0 " + ticks + "intr 0\n");
        };
        f.write(u"sys/devices/system/cpu/online"_s, "0\n");
        f.write(u"sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"_s, "4299000\n");
        f.write(u"proc/loadavg"_s, "1.21 0.98 0.87 1/10 100\n");
        const auto rapl = u"sys/class/powercap/intel-rapl:0/"_s;
        f.write(rapl + u"name"_s, "package-0\n");
        f.write(rapl + u"energy_uj"_s, "1000000\n");
        f.write(u"proc/meminfo"_s, "MemTotal: 1000000 kB\nMemAvailable: 300000 kB\n");
        f.write(u"proc/swaps"_s, "Filename Type Size Used Priority\n");
        f.app(u"editor"_s, 101, "Editor");
        f.pss(101, 262144);
        stat(100, 900);

        const int events = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(events >= 0);
        const auto closeEvents = qScopeGuard([&] { ::close(events); });
        QVERIFY(inotify_add_watch(events, QFile::encodeName(f.dir.filePath(u"proc/stat"_s)).constData(),
                                  IN_OPEN | IN_CLOSE_WRITE | IN_CLOSE_NOWRITE) >= 0);
        const auto reads = [&] {
            int count = 0;
            alignas(inotify_event) char buffer[2048];
            ssize_t length;
            while ((length = ::read(events, buffer, sizeof buffer)) > 0) {
                for (ssize_t offset = 0; offset < length;) {
                    const auto *event = reinterpret_cast<const inotify_event *>(buffer + offset);
                    // Count read closes. Writer opens and writes are interleaved
                    // with closes, so distinct file accesses cannot coalesce.
                    count += bool(event->mask & IN_CLOSE_NOWRITE);
                    offset += sizeof(inotify_event) + event->len;
                }
            }
            return count;
        };
        About::AboutWindow window(f.paths);
        stopWhenHidden(window);
        EndTaskFixture endTask;
        endTask.source.procRoot = f.paths.path(u"proc"_s);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(endTask.source);
        window.show();
        window.activateWindow();
        auto *tree = window.findChild<QTreeView *>();
        auto *model = tree->model();
        QTRY_COMPARE(model->rowCount(), 2);
        QCOMPARE(reads(), 1);
        auto *stack = window.findChild<QStackedWidget *>();
        auto *apps = stack->widget(0);
        const auto appLabel = [&](const QString &name) {
            for (auto *label : apps->findChildren<QLabel *>())
                if (label->accessibleName() == name)
                    return label;
            return static_cast<QLabel *>(nullptr);
        };
        auto *swap = appLabel(u"Virtual Memory"_s);
        QVERIFY(swap);
        QCOMPARE(swap->text(), u"Off"_s);
        const QPersistentModelIndex editor(model->index(0, 0));
        QCOMPARE(editor.data().toString(), u"Editor"_s);
        tree->setCurrentIndex(editor);
        QVERIFY(window.m_endTask->isEnabled());
        auto *timer = window.findChild<QTimer *>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(timer);
        QCOMPARE(timer->interval(), 2000);

        // The initial sample opens stat without producing a point. Both
        // regular ticks have graph and application CPU.
        stat(300, 1700);
        QTRY_COMPARE_WITH_TIMEOUT(model->index(1, 1).data().toString(), u"20.0%"_s, 3500);
        QCOMPARE(reads(), 1);
        stat(600, 2400);
        QTRY_COMPARE_WITH_TIMEOUT(model->index(1, 1).data().toString(), u"30.0%"_s, 3500);
        QCOMPARE(reads(), 1);
        auto *header = tree->header();
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                          QPoint(header->sectionViewportPosition(3) + 5, header->height() / 2));
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of CPU"_s);
        QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
        auto *page = window.findChild<About::CpuPage *>();
        QVERIFY(page && page->isVisible());
        const auto value = [&](const QString &name) {
            for (auto *label : page->findChildren<QLabel *>())
                if (label->accessibleName() == name)
                    return label->text();
            return QString();
        };
        QCOMPARE(value(u"Usage"_s), u"30.0%"_s);
        QCOMPARE(value(u"Speed"_s), u"—"_s);
        QVERIFY(value(u"Power"_s).isEmpty());
        QTRY_COMPARE(value(u"Load average"_s), u"1.21 · 0.98 · 0.87"_s);
        QCOMPARE(value(u"Power"_s), u"—"_s);
        QCOMPARE(reads(), 1);
        QCOMPARE(value(u"Usage"_s), u"30.0%"_s);
        QVERIFY(!window.m_closeApplication->isEnabled() && !window.m_endTask->isEnabled());
        QCOMPARE(tree->currentIndex(), QModelIndex(editor));
        window.resetSteadyStateCounters();
        QSignalSpy changed(model, &QAbstractItemModel::dataChanged);

        // These are visible only after the Applications sample on return.
        f.app(u"viewer"_s, 102, "Viewer");
        f.pss(102, 128);
        f.pss(101, 524288);
        f.write(u"proc/swaps"_s, "Filename Type Size Used Priority\n/var/swap file 1024 0 -2\n");
        f.write(rapl + u"energy_uj"_s, "3000000\n");
        stat(1000, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(value(u"Usage"_s), u"40.0%"_s, 3500);
        QCOMPARE(reads(), 1);
        QCOMPARE(value(u"Speed"_s), u"4.30 GHz"_s);
        QVERIFY(value(u"Power"_s).endsWith(u" W"_s));
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, 0);
        QCOMPARE(changed.size(), 0);
        QCOMPARE(model->rowCount(), 2);
        QCOMPARE(swap->text(), u"Off"_s);

        window.hide();
        f.write(rapl + u"energy_uj"_s, "8000000\n");
        QVERIFY(!timer->isActive());
        window.show();
        QCOMPARE(value(u"Power"_s), u"—"_s);
        QTRY_COMPARE(value(u"Load average"_s), u"1.21 · 0.98 · 0.87"_s);
        QCOMPARE(value(u"Power"_s), u"—"_s);
        QTest::keyClick(&window, Qt::Key_1, Qt::ControlModifier);
        const auto cpu = [&] { return model->index(editor.row(), 1); };
        QCOMPARE(cpu().data().toString(), u"—"_s);
        QCOMPARE(cpu().data(Qt::ToolTipRole).toString(), u"Measuring CPU usage"_s);
        QCOMPARE(model->index(editor.row(), 3).data().toString(), u"—"_s);
        QCOMPARE(model->index(editor.row(), 3).data(Qt::AccessibleTextRole).toString(), u"Measuring CPU usage"_s);
        QTRY_COMPARE(model->rowCount(), 3);
        QCOMPARE(tree->currentIndex(), QModelIndex(editor));
        QCOMPARE(model->index(editor.row(), 2).data().toString(), u"512.0 MB"_s);
        QTRY_VERIFY(swap->text() != u"Off"_s); // Fitted by a later layout.
        QCOMPARE(cpu().data().toString(), u"—"_s);
        const auto cpuPageUsage = value(u"Usage"_s);
        stat(1500, 3500);
        const auto systemCpu = [&] {
            for (int row = 0; row < model->rowCount(); ++row)
                if (model->index(row, 0).data() == u"Linux"_s)
                    return model->index(row, 1).data().toString();
            return QString();
        };
        QTRY_COMPARE_WITH_TIMEOUT(systemCpu(), u"50.0%"_s, 3500);
        QCOMPARE(value(u"Usage"_s), cpuPageUsage);
        QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(value(u"Power"_s), u"—"_s);
    }

    void pageSwitchCancelsQueuedSample()
    {
        Fixture f;
        f.write(u"proc/stat"_s, "cpu 100 0 0 900\ncpu0 100 0 0 900\nintr 0\n");
        f.write(u"proc/loadavg"_s, "2.00 0.00 0.00 1/10 100\n");
        auto *pool = QThreadPool::globalInstance();
        const int previous = pool->maxThreadCount();
        QSemaphore entered, unblock;
        // The first Applications task is in flight from the window's perspective
        // while the sole worker slot is held here.
        pool->setMaxThreadCount(1);
        pool->start([&] { entered.release(); unblock.acquire(); });
        About::AboutWindow window(f.paths);
        const auto release = qScopeGuard([&] {
            unblock.release();
            pool->waitForDone();
            pool->setMaxThreadCount(previous);
        });
        QVERIFY(entered.tryAcquire(1, 2000));
        window.show();
        window.activateWindow();
        QTRY_COMPARE(window.steadyStateCounters().memoryReadRequests, 1);
        auto *timer = window.findChild<QTimer *>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(timer);
        QTRY_VERIFY(timer->remainingTime() < 1700);
        QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
        QVERIFY(timer->remainingTime() > 1750);
        auto *page = window.findChild<About::CpuPage *>();
        QVERIFY(page);
        QCOMPARE(window.steadyStateCounters().machineInfoTransfers, 0);
        unblock.release();
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        auto *graph = page->findChild<QWidget *>(u"cpuGraph"_s);
        QVERIFY(graph->accessibleDescription().startsWith(u"Current —"_s));
        QCOMPARE(window.findChild<QTreeView *>()->model()->rowCount(), 0);
        QCOMPARE(window.steadyStateCounters().memoryReadRequests, 1);
    }

    void intervalTransitions_data()
    {
        QTest::addColumn<QByteArray>("phase");
        QTest::addColumn<bool>("pause");
        for (const QByteArray phase : {"queued", "running", "finished"}) {
            QTest::newRow((phase + "-rate").constData()) << phase << false;
            QTest::newRow((phase + "-pause-resume").constData()) << phase << true;
        }
    }

    void intervalTransitions()
    {
        QFETCH(QByteArray, phase);
        QFETCH(bool, pause);
        using Interval = About::AboutWindow::CpuInterval;
        using Kind = About::AboutWindow::SampleKind;
        const auto rapl = u"sys/class/powercap/intel-rapl:0/"_s;
        Fixture f;
        const auto stat = [&](int busy, int idle, int energy) {
            const auto counters = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + '\n';
            f.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters + "intr 0\n");
            f.write(rapl + u"energy_uj"_s, QByteArray::number(energy));
        };
        f.write(rapl + u"name"_s, "package-0\n");
        stat(100, 100, 1000000);
        std::atomic_bool gate = false;
        QSemaphore entered, unblock;
        CpuClockTrace clockTrace;
        auto *pool = QThreadPool::globalInstance();
        const int previous = pool->maxThreadCount();
        About::AboutWindow window(f.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        const auto release = qScopeGuard([&] {
            unblock.release();
            pool->waitForDone();
            pool->setMaxThreadCount(previous);
        });
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        pool->start([&, paths = f.paths, machine = *window.m_machine] {
            window.m_cpuCollector = std::make_unique<About::CpuCollector>(paths, machine, [&] {
                if (gate.exchange(false)) {
                    entered.release();
                    unblock.acquire();
                }
                return clockTrace.read();
            });
        });
        pool->waitForDone();
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        stat(125, 175, 1200000);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.last().p, 25.);
        QCOMPARE(window.m_cpuHistory.size(), 1);

        if (phase == "queued") {
            pool->setMaxThreadCount(1);
            pool->start([&] { entered.release(); unblock.acquire(); });
            QVERIFY(entered.tryAcquire(1, 2000));
        } else if (phase == "running") {
            gate = !pause;
        }
        // Complete the pause seed before gating the replacement foreground seed.
        if (pause) {
            window.setCpuInterval(Interval::Paused);
            if (phase != "queued") {
                QTRY_VERIFY(!window.m_refreshActive);
                gate = phase == "running";
            }
            window.setCpuInterval(Interval::FiveSeconds);
        } else {
            window.setCpuInterval(Interval::FiveSeconds);
        }
        const auto replaced = window.m_stop.get_token();
        if (phase == "running")
            QVERIFY(entered.tryAcquire(1, 2000));
        if (phase == "finished") {
            for (int i = 0; i < 200 && !window.m_watcher.future().isFinished(); ++i)
                QTest::qSleep(5);
            QVERIFY(window.m_watcher.future().isFinished());
            QVERIFY(window.m_refreshActive); // No GUI delivery yet.
        }
        if (pause) {
            window.setCpuInterval(Interval::Paused);
            QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
            QCOMPARE(window.m_timer->interval(), 2000);
        }
        window.selectPage(0);
        QCOMPARE(window.m_timer->interval(), 2000);
        window.selectPage(Window::Page::Cpu);
        window.setCpuInterval(Interval::HalfSecond);
        QCOMPARE(window.m_timer->interval(), 500);
        QVERIFY(replaced.stop_requested());
        stat(500, 500, 5000000);
        unblock.release();
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        const auto finalSeed = window.m_watcher.result();
        QCOMPARE(finalSeed.task.kind, Kind::Seed);
        QCOMPARE(finalSeed.task.cadence.count(), 500);
        QCOMPARE(finalSeed.task.resetUsage, false);
        QVERIFY(finalSeed.task.resetPower && finalSeed.seeded);
        QCOMPARE(finalSeed.cpu->power->state, About::CpuPowerState::Baseline);
        QCOMPARE(window.m_cpuHistory.size(), 1);
        const auto sampleClockStart = clockTrace.reads.size();
        QVERIFY(sampleClockStart >= 2);
        QCOMPARE(finalSeed.cpu->sampleTime.monotonic, clockTrace.reads.at(sampleClockStart - 2));
        const auto seedPowerTime = clockTrace.reads.last();
        stat(580, 520, 6000000);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        const auto sample = window.m_watcher.result().cpu;
        QCOMPARE(clockTrace.reads.size(), sampleClockStart + 2);
        QCOMPARE(sample->sampleTime.monotonic, clockTrace.reads.at(sampleClockStart));
        const auto elapsed = std::chrono::duration<double>(clockTrace.reads.last() - seedPowerTime).count();
        QVERIFY(sample->power->watts);
        QVERIFY(qAbs(*sample->power->watts * elapsed - 1.) < 1e-9);
        QCOMPARE(window.m_cpuHistory.size(), 2);
        QCOMPARE(window.m_cpuHistory.last().cadenceMs, 500);
        QCOMPARE(window.m_cpuHistory.last().p, 80.);
        QCOMPARE(window.m_cpuHistory.last().breakBefore, false);
    }

    void intervalPauseAndVisibility()
    {
        using Interval = About::AboutWindow::CpuInterval;
        Fixture f;
        const auto stat = [&](int busy, int idle) {
            const auto counters = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + '\n';
            f.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters + "intr 0\n");
        };
        stat(100, 100);
        About::AboutWindow window(f.paths);
        stopWhenHidden(window);
        window.m_timer->disconnect(&window);
        window.selectPage(Window::Page::Cpu);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        stat(150, 150);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), 1);
        auto *graph = window.m_cpuPage->findChild<QWidget *>("cpuGraph");
        const QString frozen = graph->accessibleDescription();
        QVERIFY(frozen.contains("50.0%"));
        window.setCpuInterval(Interval::Paused);
        auto *threads = window.m_cpuPage->findChild<QWidget *>("cpuCores");
        QVERIFY(threads);
        const auto buttons = window.m_cpuPage->findChildren<QPushButton *>();
        buttons.at(1)->click();
        QVERIFY(threads->isVisible());
        buttons.at(0)->click();
        QVERIFY(graph->isVisible());
        window.hide();
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        window.show();
        QTRY_VERIFY(window.windowHandle()->isExposed());
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QCOMPARE(graph->accessibleDescription(), frozen);

        stat(200, 200);
        window.selectPage(0);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 2000);
        stat(230, 270);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), 2);
        QCOMPARE(window.m_cpuHistory.last().cadenceMs, 2000);
        // Hiding while paused still breaks the first valid shared point.
        QVERIFY(window.m_cpuHistory.last().breakBefore);
        window.selectPage(Window::Page::Cpu);
        QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
        QCOMPARE(window.m_timer->interval(), 2000);
        QVERIFY(graph->accessibleDescription().startsWith("Current 50.0%"));
        QVERIFY(graph->accessibleDescription().contains("minimum 30.0%"));
        window.showMinimized();
        window.setCpuInterval(Interval::FiveSeconds);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(!window.m_timer->isActive());
        window.showNormal();
        QTRY_VERIFY(window.m_timer->isActive() && !window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 5000);
        stat(270, 330);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_cpuHistory.last().breakBefore);
        QCOMPARE(window.m_cpuHistory.last().p, 40.);
        window.hide();
        window.setCpuInterval(Interval::OneSecond);
        QVERIFY(!window.m_timer->isActive() && !window.m_refreshActive);
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        window.show();
        QTRY_VERIFY(window.m_timer->isActive() && !window.m_refreshActive);
        QCOMPARE(window.m_timer->interval(), 1000);
        stat(310, 390);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_cpuHistory.last().breakBefore);

        About::AboutWindow fresh(f.paths);
        QCOMPARE(fresh.m_cpuInterval, Interval::Inherit);
        fresh.selectPage(Window::Page::Cpu);
        fresh.show();
        QTRY_VERIFY(fresh.m_timer->isActive());
        QCOMPARE(fresh.m_timer->interval(), 2000);
    }

    void halfSecondCaptureSpacing()
    {
        Fixture f;
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\nintr 0\n");
        About::AboutWindow window(f.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.setCpuInterval(About::AboutWindow::CpuInterval::HalfSecond);
        window.selectPage(Window::Page::Cpu);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        const auto seed = window.m_watcher.result().cpu->sampleTime.monotonic;
        f.write(u"proc/stat"_s, "cpu 125 0 0 175\ncpu0 125 0 0 175\nintr 0\n");
        QTRY_COMPARE(window.m_cpuHistory.size(), 1);
        using namespace std::chrono_literals;
        QVERIFY(window.m_currentUsageSample);
        const auto elapsed = window.m_currentUsageSample->monotonic - seed;
        QVERIFY2(elapsed >= 400ms && elapsed <= 750ms,
                 qPrintable(QString::number(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count())));
        QCOMPARE(window.m_cpuHistory.last().p, 25.);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
    }

    void cachedPerCoreLocaleChange_data()
    {
        QTest::addColumn<bool>("paused");
        QTest::newRow("running") << false;
        QTest::newRow("paused") << true;
    }

    void cachedPerCoreLocaleChange()
    {
        QFETCH(bool, paused);
        Fixture f;
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\nintr 0\n");
        f.write(u"sys/devices/system/cpu/online"_s, "0\n");
        f.write(u"sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"_s, "4500000\n");

        About::AboutWindow window(f.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.setLocale(QLocale("en_US"));
        window.m_timer->disconnect(&window); // Supply the only regular tick below.
        window.selectPage(Window::Page::Cpu);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        auto *page = window.m_cpuPage;
        page->findChildren<QPushButton *>().at(1)->click();
        QTRY_VERIFY(!window.m_refreshActive);
        f.write(u"proc/stat"_s, "cpu 130 0 0 150\ncpu0 130 0 0 150\nintr 0\n");
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), 1);
        if (paused)
            window.setCpuInterval(About::AboutWindow::CpuInterval::Paused);
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_timer->isActive());
        QCOMPARE(window.m_background, paused);

        auto *cores = page->findChild<QAbstractScrollArea *>(u"cpuCores"_s);
        QVERIFY(cores && cores->isVisible());
        QVERIFY(cores->property("numberRowsVisible").toBool());
        QCOMPARE(cores->property("columnsPerRow").toInt(), 1);
        auto *viewport = cores->viewport();
        const QFont small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
        const QFontMetrics metrics(small);
        const int origin = metrics.horizontalAdvance(u"GHz"_s) + 10;
        const auto clockMatches = [&](const QString &label) {
            QImage actual(viewport->size(), QImage::Format_RGB32);
            viewport->render(&actual);
            QImage expected = actual;
            const int y = 2 * cores->fontMetrics().height() + cores->property("barHeight").toInt();
            const QRect clock(origin, y, viewport->width() - origin, metrics.height());
            QPainter painter(&expected);
            painter.fillRect(clock, actual.pixelColor(origin, y));
            painter.setPen(cores->palette().color(QPalette::Text));
            painter.setFont(QFont(small.resolve(cores->font()), viewport));
            painter.drawText(clock, Qt::AlignCenter, label);
            painter.end();
            return actual.copy(clock) == expected.copy(clock);
        };
        QVERIFY(clockMatches(u"4.5"_s));

        const QPoint pos((origin + viewport->width()) / 2, cores->fontMetrics().height());
        const QPoint global = viewport->mapToGlobal(pos);
        QCursor::setPos(global);
        QCoreApplication::processEvents();
        const auto hideTip = qScopeGuard([] { QToolTip::hideText(); });
        QHelpEvent hover(QEvent::ToolTip, pos, global);
        QApplication::sendEvent(viewport, &hover);
        QVERIFY(QToolTip::isVisible());
        QVERIFY(QToolTip::text().contains(u"Usage: 37.5%"_s));
        QVERIFY(QToolTip::text().contains(u"Clock: 4,500 MHz"_s));

        QSignalSpy completed(&window.m_watcher, &QFutureWatcherBase::finished);
        page->setLocale(QLocale("de_DE"));
        QVERIFY(clockMatches(u"4,5"_s));
        QVERIFY(QToolTip::isVisible());
        QVERIFY(QToolTip::text().contains(u"Usage: 37,5%"_s));
        QVERIFY(QToolTip::text().contains(u"Clock: 4.500 MHz"_s));
        QCOMPARE(completed.count(), 0);
        QVERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), 1);
    }

    void perCoreSampling_data()
    {
        QTest::addColumn<bool>("inFlight");
        QTest::newRow("idle-worker") << false;
        QTest::newRow("regular-in-flight") << true;
    }

    void perCoreSampling()
    {
        QFETCH(bool, inFlight);
        const QLocale previous;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previous); });
        QLocale::setDefault(QLocale::c());
        Fixture f;
        const auto stat = [&](int user, int idle) {
            const QByteArray ticks = QByteArray::number(user) + " 0 0 " + QByteArray::number(idle) + " 0 0 0 0\n";
            f.write(u"proc/stat"_s, "cpu " + ticks + "cpu0 " + ticks + "intr 0\n");
        };
        const auto topology = u"sys/devices/system/cpu/cpu0/topology/"_s;
        const auto hwmon = u"sys/class/hwmon/hwmon0/"_s;
        const auto rapl = u"sys/class/powercap/intel-rapl:0/"_s;
        const auto clock = u"sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"_s;
        const auto core = hwmon + u"temp2_input"_s;
        const auto package = hwmon + u"temp1_input"_s;
        const auto energy = rapl + u"energy_uj"_s;
        const auto load = u"proc/loadavg"_s;
        f.write(u"sys/devices/system/cpu/online"_s, "0\n");
        f.write(topology + u"core_cpus_list"_s, "0\n");
        f.write(topology + u"core_id"_s, "0\n");
        f.write(topology + u"physical_package_id"_s, "0\n");
        f.write(hwmon + u"name"_s, "coretemp\n");
        f.write(hwmon + u"temp1_label"_s, "Package id 0\n");
        f.write(hwmon + u"temp2_label"_s, "Core 0\n");
        f.write(package, "38000\n");
        f.write(core, "43000\n");
        f.write(rapl + u"name"_s, "package-0\n");
        f.write(energy, "1000000\n");
        f.write(clock, "4299000\n");
        f.write(load, "1.21 0.98 0.87 1/10 100\n");
        stat(100, 900);

        const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(notify >= 0);
        const auto closeNotify = qScopeGuard([&] { ::close(notify); });
        QHash<int, QString> files;
        for (const auto &path : {u"proc/stat"_s, clock, energy, package, load, core}) {
            const int watch = inotify_add_watch(notify, QFile::encodeName(f.dir.filePath(path)).constData(),
                                               IN_OPEN | IN_CLOSE_WRITE | IN_CLOSE_NOWRITE);
            QVERIFY(watch >= 0);
            files.insert(watch, path);
        }
        const auto reads = [&] {
            QHash<QString, int> counts;
            alignas(inotify_event) char buffer[2048];
            ssize_t length;
            while ((length = ::read(notify, buffer, sizeof buffer)) > 0) {
                for (ssize_t offset = 0; offset < length;) {
                    const auto *event = reinterpret_cast<const inotify_event *>(buffer + offset);
                    if (event->mask & IN_CLOSE_NOWRITE)
                        ++counts[files.value(event->wd)];
                    offset += sizeof(inotify_event) + event->len;
                }
            }
            return counts;
        };

        CpuClockTrace clockTrace;
        About::AboutWindow window(f.paths);
        stopWhenHidden(window);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        // This test supplies its own regular ticks. Keep the timer running
        // for the sampling gates and timer-ID checks.
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        window.m_cpuCollector = std::make_unique<About::CpuCollector>(f.paths, *window.m_machine,
            [&] { return clockTrace.read(); });
        QCOMPARE(reads().value(core), 0);
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(reads().value(core), 0);
        auto *page = window.m_cpuPage;
        const auto buttons = page->findChildren<QPushButton *>();
        auto *cores = page->findChild<QWidget *>(u"cpuCores"_s);
        const auto description = [&] {
            return QAccessible::queryAccessibleInterface(cores)->text(QAccessible::Description);
        };
        QVERIFY(buttons[0]->isChecked());
        stat(200, 1000);
        f.write(energy, "1200000\n");
        const auto totalClockStart = clockTrace.reads.size();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        auto totalResult = window.m_watcher.result();
        QCOMPARE(totalResult.cpu->totalPercent, 50.);
        const auto totalReads = reads();
        QCOMPARE(totalReads.value(package), 1);
        QCOMPARE(totalReads.value(core), 0);
        const auto timerId = window.m_timer->id();
        const int points = window.m_cpuHistory.size();
        const auto lastTime = window.m_cpuHistory.last().timeMs;

        auto *pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        QSemaphore entered, unblock;
        const auto release = qScopeGuard([&] {
            if (inFlight) {
                unblock.release();
                pool->waitForDone();
                pool->setMaxThreadCount(threads);
            }
        });
        stat(240, 1160);
        f.write(energy, "1500000\n");
        f.write(clock, "3200000\n");
        const auto inFlightClockStart = clockTrace.reads.size();
        if (inFlight) {
            pool->waitForDone();
            pool->setMaxThreadCount(1);
            pool->start([&] { entered.release(); unblock.acquire(); });
            QVERIFY(entered.tryAcquire(1, 1000));
            window.refresh();
        }
        buttons[1]->click();
        QVERIFY(description().contains("usage 50.0%, clock 4299 MHz, temperature —"));
        QCOMPARE(window.m_timer->id(), timerId);
        QCOMPARE(window.m_cpuHistory.size(), points);
        QVERIFY(!window.m_stop.stop_requested());
        if (inFlight) {
            QVERIFY(window.m_coreReadPending && !window.m_coreReadActive);
            unblock.release();
        }
        QTRY_VERIFY_WITH_TIMEOUT(description().contains("temperature 43 °C"), 1000);
        QCOMPARE(window.m_timer->id(), timerId);
        QCOMPARE(window.m_cpuHistory.size(), points + int(inFlight));
        if (!inFlight)
            QCOMPARE(window.m_cpuHistory.last().timeMs, lastTime);
        const auto sensorReads = reads();
        QCOMPARE(sensorReads.value(core), 1);
        for (const auto &file : {u"proc/stat"_s, clock, energy, package, load})
            QCOMPARE(sensorReads.value(file), int(inFlight));
        const auto sensorResult = window.m_watcher.result();
        QVERIFY(sensorResult.task.kind == About::AboutWindow::SampleKind::CoreTemperatures && sensorResult.cpu);
        QVERIFY(!sensorResult.cpu->aggregateTicks && !sensorResult.cpu->power && !sensorResult.cpu->load);
        QVERIFY(!sensorResult.cpu->cpus[0].usagePercent && !sensorResult.cpu->cpus[0].clockMHz);

        const auto baseline = window.m_currentUsageSample->monotonic;
        const auto baselineClockStart = inFlight ? inFlightClockStart : totalClockStart;
        QVERIFY(clockTrace.reads.size() >= baselineClockStart + 2);
        QCOMPARE(baseline, clockTrace.reads.at(baselineClockStart));
        const auto baselinePowerTime = clockTrace.reads.at(baselineClockStart + 1);
        stat(300, 1300);
        f.write(energy, "2200000\n");
        const auto regularClockStart = clockTrace.reads.size();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        const auto regular = window.m_watcher.result();
        QCOMPARE(reads().value(core), 1);
        QCOMPARE(regular.cpu->cpus[0].usagePercent, inFlight ? 30. : 25.);
        QCOMPARE(clockTrace.reads.size(), regularClockStart + 2);
        QCOMPARE(regular.cpu->sampleTime.monotonic, clockTrace.reads.at(regularClockStart));
        const auto elapsed = std::chrono::duration<double>(clockTrace.reads.last() - baselinePowerTime).count();
        QVERIFY(regular.cpu->power->watts);
        const double expected = (inFlight ? 0.7 : 1.0) / elapsed;
        QVERIFY(qAbs(*regular.cpu->power->watts - expected) < expected * 1e-9);

        buttons[0]->click();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(reads().value(core), 0);
        buttons[1]->click();
        const int pointsBeforeOverlap = window.m_cpuHistory.size();
        window.refresh(); // A timer deadline arrives while the sensor task owns the worker.
        QVERIFY(window.m_regularSamplePending);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(reads().value(core), 2);
        QCOMPARE(window.m_cpuHistory.size(), pointsBeforeOverlap + 1);
        QCOMPARE(window.m_timer->id(), timerId);
        window.hide();
        QVERIFY(!window.m_timer->isActive());
        // Let the native hide settle before resuming the same window.
        QTRY_VERIFY(!window.windowHandle()->isExposed());
        window.refresh();
        QVERIFY(!window.m_refreshActive);
        QCOMPARE(reads().value(core), 0);
        window.show();
        QTRY_VERIFY_WITH_TIMEOUT(!window.m_refreshActive
            && description().contains("usage —, clock —, temperature 43 °C"), 1000);
        QCOMPARE(reads().value(core), 1);
        window.showMinimized();
        QTRY_VERIFY(!window.m_timer->isActive());
        window.refresh();
        QCOMPARE(reads().value(core), 0);
        window.selectPage(0);
        window.showNormal();
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(window.m_timer->isActive());
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(reads().value(core), 0);

        // Finish a sensor task on the worker while its GUI delivery is still queued.
        // The deferred tick, temperatures and old deadline belong to that selection.
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(reads().value(core), 1);
        buttons[0]->click();
        f.write(core, "49000\n");
        buttons[1]->click();
        window.refresh();
        QVERIFY(window.m_regularSamplePending);
        for (int i = 0; i < 200 && !window.m_watcher.future().isFinished(); ++i)
            QTest::qSleep(5);
        QVERIFY(window.m_watcher.future().isFinished() && window.m_coreReadActive);
        QCOMPARE(window.m_watcher.future().result().cpu->cpus[0].coreCelsius, 49);
        QCOMPARE(reads().value(core), 1);
        const int frozenPoints = window.m_cpuHistory.size();
        QStringList delivered;
        const auto record = connect(&window.m_watcher, &QFutureWatcherBase::finished, this, [&] {
            delivered.append(description());
        });
        const auto remove = qScopeGuard([&] { disconnect(record); });
        if (inFlight) {
            window.setCpuInterval(About::AboutWindow::CpuInterval::Paused);
            window.selectPage(0);
            QTRY_VERIFY(!window.m_refreshActive);
            QCOMPARE(window.m_watcher.result().task.page, About::AboutWindow::Page::Applications);
            const auto appReads = reads();
            QCOMPARE(appReads.value(core), 0);
            QCOMPARE(appReads.value(u"proc/stat"_s), 1);
            window.selectPage(Window::Page::Cpu);
            QTRY_VERIFY(!window.m_refreshActive);
            QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
            QCOMPARE(window.m_timer->interval(), 2000);
            const auto shared = reads();
            QCOMPARE(shared.value(core), 0);
            QCOMPARE(shared.value(u"proc/stat"_s), 1);
        }
        f.write(core, "47000\n");
        window.setCpuInterval(About::AboutWindow::CpuInterval::OneSecond);
        QVERIFY(!window.m_regularSamplePending);
        QVERIFY(!description().contains("49 °C"));
        QTRY_VERIFY(!window.m_refreshActive && description().contains("47 °C"));
        for (const auto &text : delivered)
            QVERIFY(!text.contains("49 °C"));
        QCOMPARE(window.m_cpuHistory.size(), frozenPoints);
        const auto freshReads = reads();
        QCOMPARE(freshReads.value(core), 1);
        QCOMPARE(freshReads.value(u"proc/stat"_s), 1);
    }

    void absentCoreTemperatureSampling()
    {
        using namespace About;
        Fixture f;
        const auto hwmon = u"sys/class/hwmon/hwmon0/"_s;
        const auto package = hwmon + u"temp1_input"_s, core = hwmon + u"temp2_input"_s;
        const auto stat = [&](int tick, bool secondCpu) {
            const auto row = QByteArray::number(tick) + " 0 0 100 0 0 0 0\n";
            f.write(u"proc/stat"_s, "cpu " + row + "cpu0 " + row + (secondCpu ? "cpu1 " + row : "") + "intr 0\n");
        };
        stat(10, true);
        f.write(u"sys/devices/system/cpu/online"_s, "0-1\n");
        for (int cpu : {0, 1}) {
            const auto topology = u"sys/devices/system/cpu/cpu%1/topology/"_s.arg(cpu);
            f.write(topology + u"core_cpus_list"_s, QByteArray::number(cpu) + '\n');
            f.write(topology + u"core_id"_s, QByteArray::number(cpu) + '\n');
            f.write(topology + u"physical_package_id"_s, "0\n");
        }
        f.write(hwmon + u"name"_s, "coretemp\n");
        f.write(package, "42000\n");
        f.write(core, "46000\n");

        const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(notify >= 0);
        const auto closeNotify = qScopeGuard([&] { ::close(notify); });
        const int watch = inotify_add_watch(notify, QFile::encodeName(f.dir.filePath(core)).constData(), IN_OPEN);
        QVERIFY(watch >= 0);
        const auto coreOpens = [&] {
            int count = 0;
            alignas(inotify_event) char buffer[256];
            ssize_t length;
            while ((length = ::read(notify, buffer, sizeof buffer)) > 0) {
                for (ssize_t offset = 0; offset < length;) {
                    const auto *event = reinterpret_cast<const inotify_event *>(buffer + offset);
                    count += (event->mask & IN_OPEN) && event->wd == watch;
                    offset += sizeof(inotify_event) + event->len;
                }
            }
            return count;
        };

        Window window(f.paths);
        stopWhenHidden(window);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        auto *page = window.m_cpuPage;
        auto *cores = page->findChild<QWidget *>(u"cpuCores"_s);
        const auto buttons = page->findChildren<QPushButton *>();
        QLabel *temperature = nullptr;
        for (auto *label : page->findChildren<QLabel *>()) {
            if (label->accessibleName() == u"Temperature")
                temperature = label;
        }
        QVERIFY(temperature);
        const auto description = [&] {
            return QAccessible::queryAccessibleInterface(cores)->text(QAccessible::Description);
        };
        QVERIFY(temperature->isHidden());

        // Switching to Per core and requesting a follow-up cannot dispatch a sensor task.
        buttons[1]->click();
        QVERIFY(!window.m_refreshActive && !window.m_coreReadPending);
        window.refreshCoreTemperatures();
        QVERIFY(!window.m_refreshActive && !window.m_coreReadActive);
        QVERIFY(!description().contains("temperature"));
        QCOMPARE(coreOpens(), 0);

        // Returning to the page, resuming the window and changing cadence all seed a CPU sample.
        window.selectPage(Window::Page::Applications);
        QTRY_VERIFY(!window.m_refreshActive);
        window.selectPage(Window::Page::Cpu);
        QVERIFY(!window.m_coreReadPending);
        QVERIFY(temperature->isHidden());
        QVERIFY(!description().contains("temperature"));
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QCOMPARE(coreOpens(), 0);
        window.showMinimized();
        QTRY_VERIFY(!window.m_timer->isActive());
        window.showNormal();
        QVERIFY(temperature->isHidden());
        QVERIFY(!description().contains("temperature"));
        QTRY_VERIFY(window.m_timer->isActive() && !window.m_refreshActive);
        QVERIFY(!window.m_coreReadPending);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QCOMPARE(coreOpens(), 0);
        window.setCpuInterval(Window::CpuInterval::OneSecond);
        QVERIFY(!window.m_coreReadPending);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Seed);
        QCOMPARE(coreOpens(), 0);

        stat(20, false);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Regular);
        QCOMPARE(coreOpens(), 0);

        // The regular tick discovers returning sensors. The follow-up owns the only core read.
        f.write(hwmon + u"temp1_label"_s, "Package id 0\n");
        f.write(hwmon + u"temp2_label"_s, "Core 0\n");
        stat(30, true);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive && description().contains("46 °C"));
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::CoreTemperatures);
        QVERIFY(window.m_hasCoreTemperatureSensors);
        QCOMPARE(coreOpens(), 1);
        QVERIFY(temperature->isVisible());
        QCOMPARE(temperature->text(), QString("42 °C"));

        // A second hotplug pass removes the core sensor but keeps the package.
        stat(40, false);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(coreOpens(), 1);
        QVERIFY(QFile::remove(f.dir.filePath(hwmon + u"temp2_label"_s)));
        stat(50, true);
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(!window.m_hasCoreTemperatureSensors && !window.m_coreReadActive && !window.m_coreReadPending);
        QVERIFY(window.m_coreTemperatures.empty() && !window.m_cpuReadingsHaveTemperatures);
        QVERIFY(!description().contains("temperature"));
        QCOMPARE(window.m_watcher.result().task.kind, Window::SampleKind::Regular);
        QCOMPARE(coreOpens(), 0);
        QVERIFY(temperature->isVisible());
        QCOMPARE(temperature->text(), QString("42 °C"));
    }

    void immediatePageSwitchSeedsUsage_data()
    {
        QTest::addColumn<int>("delay");
        QTest::newRow("right-after-tick") << 0;
        QTest::newRow("late-in-interval") << 1250;
    }

    void immediatePageSwitchSeedsUsage()
    {
        QFETCH(int, delay);
        Fixture f;
        const auto stat = [&](int busy, int idle) {
            const auto counters = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + '\n';
            f.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters + "intr 0\n");
        };
        f.write(u"sys/devices/system/cpu/online"_s, "0\n");
        f.write(u"sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"_s, "4200000\n");
        stat(100, 100);
        About::AboutWindow window(f.paths);
        const auto settled = [&] { return !window.m_refreshActive && !window.m_immediateSamplePending; };
        window.show();
        QTRY_VERIFY(settled());
        stat(200, 200);
        QTRY_COMPARE(window.m_cpuHistory.size(), 1);
        stat(300, 300);
        QTRY_COMPARE(window.m_cpuHistory.size(), 2);
        if (delay)
            QTest::qWait(delay);
        stat(400, 400);
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(settled());
        QCOMPARE(window.m_cpuHistory.size(), 2);
        QCOMPARE(window.m_cpuHistory.last().p, 50.);
        stat(480, 420);
        QTRY_COMPARE(window.m_cpuHistory.size(), 3);
        QCOMPARE(window.m_cpuHistory.last().p, 80.);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
        const auto labels = window.m_cpuPage->findChildren<QLabel *>();
        const auto speed = std::ranges::find_if(labels, [](QLabel *label) {
            return label->accessibleName() == u"Speed"_s;
        });
        QVERIFY(speed != labels.end());
        QVERIFY((*speed)->text().endsWith(u" GHz"_s));
        const auto measuredSpeed = (*speed)->text();
        window.selectPage(0);
        QTRY_VERIFY(settled());
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(settled());
        QCOMPARE(window.m_cpuHistory.size(), 3);
        QCOMPARE((*speed)->text(), measuredSpeed);

        if (delay)
            QTest::qWait(delay);
        stat(500, 500);
        window.selectPage(0);
        QTRY_VERIFY(settled());
        QCOMPARE(window.m_cpuHistory.size(), 3);
        stat(530, 570);
        QTRY_COMPARE(window.m_cpuHistory.size(), 4);
        QCOMPARE(window.m_cpuHistory.last().p, 30.);
        QVERIFY(!window.m_cpuHistory.last().breakBefore);
    }

    void startupAndResumeSeedFirstTick_data()
    {
        QTest::addColumn<bool>("startOnCpu");
        QTest::newRow("applications-startup") << false;
        QTest::newRow("cpu-startup") << true;
    }

    void startupAndResumeSeedFirstTick()
    {
        QFETCH(bool, startOnCpu);
        Fixture f;
        const auto stat = [&](int busy, int idle) {
            const auto counters = QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle) + '\n';
            f.write(u"proc/stat"_s, "cpu " + counters + "cpu0 " + counters + "intr 0\n");
        };
        stat(100, 100);
        About::AboutWindow window(f.paths);
        stopWhenHidden(window);
        if (startOnCpu)
            window.selectPage(Window::Page::Cpu);
        window.show();
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        QCOMPARE(window.m_cpuHistory.size(), 0);
        stat(125, 175);
        QTRY_COMPARE(window.m_cpuHistory.size(), 1);
        QCOMPARE(window.m_cpuHistory.last().p, 25.);
        window.selectPage(Window::Page::Cpu);
        const auto labels = window.m_cpuPage->findChildren<QLabel *>();
        const auto usage = std::ranges::find_if(labels, [](QLabel *label) {
            return label->accessibleName() == u"Usage"_s;
        });
        QVERIFY(usage != labels.end());
        QVERIFY((*usage)->text().endsWith(u"%"_s));
        window.hide();
        stat(1000, 2000);
        window.show();
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        QCOMPARE((*usage)->text(), u"—"_s);
        QCOMPARE(window.m_cpuHistory.size(), 1);
        stat(1075, 2025);
        QTRY_COMPARE(window.m_cpuHistory.size(), 2);
        QCOMPARE(window.m_cpuHistory.last().p, 75.);
        QVERIFY(window.m_cpuHistory.last().breakBefore);
    }

    void endTaskRefreshKeepsCpuValues()
    {
        Fixture f;
        f.app(u"editor"_s, 101, "Editor");
        f.pss(101, 262144);
        const auto pidStat = [&](int ticks) {
            f.write(u"proc/101/stat"_s, "101 (editor) S" + QByteArray(" 0").repeated(10) + ' '
                + QByteArray::number(ticks) + " 0" + QByteArray(" 0").repeated(6) + " 500 0\n");
        };
        pidStat(10);
        f.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\nintr 0\n");
        About::AboutWindow window(f.paths);
        window.show();
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        f.write(u"proc/stat"_s, "cpu 150 0 0 150\ncpu0 150 0 0 150\nintr 0\n");
        pidStat(30);
        auto *model = window.findChild<QTreeView *>()->model();
        QTRY_COMPARE(model->index(0, 0).data().toString(), u"Editor"_s);
        QTRY_COMPARE(model->index(0, 1).data().toString(), u"20.0%"_s);
        QCOMPARE(model->index(1, 1).data().toString(), u"30.0%"_s);

        // The confirmation targets only this test's own child.
        QProcess child;
        const auto executable = QStandardPaths::findExecutable(u"sleep"_s);
        QVERIFY(!executable.isEmpty());
        const auto terminateChild = qScopeGuard([&] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished();
            }
        });
        QVERIFY(startEndTaskChild(child, executable, ":74"));
        const auto pid = QString::number(child.processId());
        About::AppMemory app;
        app.pids.insert(pid);
        app.controlExecutables.insert(pid, QFileInfo(executable).canonicalFilePath());
        app.id = u"test-child"_s;
        auto source = About::systemEndTaskSource(About::systemPaths());
        source.attributedPids = {}; // This app has no row.
        const auto targets = About::prepareEndTask(app, {{}, ":74"}, source);
        QCOMPARE(About::endTargetCount(*targets), 1);
        const int requests = window.steadyStateCounters().memoryReadRequests;
        const int points = window.m_cpuHistory.size();
        window.confirmEndTask(u"test child"_s, targets, {});
        auto *box = window.findChild<QMessageBox *>();
        QVERIFY(box);
        for (auto *button : box->buttons())
            if (box->buttonRole(button) == QMessageBox::DestructiveRole)
                button->click();
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
        QTRY_COMPARE(window.steadyStateCounters().memoryReadRequests, requests + 1);
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.m_cpuHistory.size(), points);
        QCOMPARE(model->index(0, 1).data().toString(), u"20.0%"_s);
        QCOMPARE(model->index(1, 1).data().toString(), u"30.0%"_s);
        f.write(u"proc/stat"_s, "cpu 175 0 0 225\ncpu0 175 0 0 225\nintr 0\n");
        pidStat(55);
        QTRY_COMPARE(model->index(0, 1).data().toString(), u"25.0%"_s);
    }

    void menuActions()
    {
        EndTaskFixture fixture;
        fixture.app(u"editor"_s, 101, "Editor");
        fixture.pss(101, 128);
        About::AboutWindow window(fixture.paths);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QVERIFY(!window.findChild<QMenuBar *>());
        QVERIFY(!window.layout()->menuBar());
        QVERIFY(!window.m_settingsMenu);
        auto *view = window.m_apps;
        auto *pages = window.findChild<QStackedWidget *>();
        QTRY_COMPARE(view->model()->rowCount(), 2);
        QCOMPARE(window.m_closeApplication->parent(), &window);
        QCOMPARE(window.m_endTask->parent(), &window);
        QVERIFY(!window.m_closeApplication->isEnabled());
        QVERIFY(!window.m_endTask->isEnabled());
        const auto windowAction = [&](const QKeySequence &key) {
            const auto actions = window.actions();
            const auto action = std::ranges::find(actions, key, &QAction::shortcut);
            return action == actions.end() ? nullptr : *action;
        };
        for (const auto &shortcut : {QKeySequence("Ctrl+Q"), QKeySequence("Ctrl+1"),
                                     QKeySequence("Ctrl+2"), QKeySequence("Ctrl+3"), QKeySequence("Ctrl+4"),
                                     QKeySequence("Ctrl+5"), QKeySequence("Ctrl+6"), QKeySequence("Ctrl+7")}) {
            auto *action = windowAction(shortcut);
            QVERIFY(action);
            QCOMPARE(action->parent(), &window);
        }
        QVERIFY(!windowAction(QKeySequence("Ctrl+M")));
        QTest::keyClick(view, Qt::Key_M, Qt::ControlModifier);
        QVERIFY(!QApplication::activePopupWidget());
        QVERIFY(!window.m_settingsMenu);
        QTest::keyClick(view, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(pages->currentIndex(), 1);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(pages->currentIndex(), 0);
        QVERIFY(!window.m_settingsMenu);
        view->setFocus();
        QTest::keyClick(view, Qt::Key_Q, Qt::ControlModifier);
        QTRY_VERIFY(!window.isVisible());
        QVERIFY(!window.m_settingsMenu);

        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        view->setFocus();
        QTest::keyClick(view, Qt::Key_End);
        QTest::keyClick(view, Qt::Key_Home);
        QCOMPARE(view->selectionModel()->selectedRows().size(), 1);

        QVERIFY(window.m_closeApplication->isEnabled());
        QVERIFY(window.m_endTask->isEnabled());
        QVERIFY(!window.m_tasks);

        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        auto *accessible = QAccessible::queryAccessibleInterface(gear);
        QVERIFY(accessible);
        QCOMPARE(accessible->text(QAccessible::Name), u"Settings"_s);
        auto *accessibleAction = accessible->actionInterface();
        QVERIFY(accessibleAction);
        const auto press = QAccessibleActionInterface::pressAction();
        QVERIFY(accessibleAction->actionNames().contains(press));
        accessibleAction->doAction(press);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        auto *menu = window.m_settingsMenu;
        const auto actions = menu->actions();
        QCOMPARE(actions.size(), 9);
        QVERIFY(actions[0]->menu());
        QVERIFY(!actions[0]->isVisible());
        QVERIFY(actions[1]->isSeparator() && !actions[1]->isVisible());
        QCOMPARE(actions[2]->text(), u"Take Screenshot"_s);
        QCOMPARE(actions[3]->text(), u"Show Share of CPU"_s);
        QCOMPARE(actions[3]->parent(), &window);
        QCOMPARE(actions[4], window.m_preferencesAction);
        QCOMPARE(actions[4]->text(), u"Preferences…"_s);
        QVERIFY(actions[5]->isSeparator());
        QCOMPARE(actions[6]->text(), u"GitHub Repository"_s);
        QVERIFY(actions[7]->isSeparator());
        QCOMPARE(actions[8], windowAction(QKeySequence("Ctrl+Q")));
        QCOMPARE(QApplication::activePopupWidget(), menu);
        QTest::keyClick(menu, Qt::Key_Escape);
        QTRY_VERIFY(!menu->isVisible());
        QTRY_VERIFY(gear->hasFocus());

        QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/editor.desktop"_s)));
        QTRY_COMPARE(view->model()->rowCount(), 1);
        QVERIFY(view->selectionModel()->selectedRows().isEmpty());
        QTest::mouseClick(gear, Qt::LeftButton);
        QTRY_VERIFY(menu->isVisible());
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(actions[8]).center());
        QTRY_VERIFY(!window.isVisible());
    }

    void settingsMenuNavigation_data()
    {
        QTest::addColumn<int>("page");
        QTest::addColumn<int>("railState");
        constexpr std::array names{"apps-", "cpu-", "memory-"};
        for (int page = 0; page < 3; ++page) {
            for (int state = 0; state < 3; ++state) {
                const QByteArray row = QByteArray(names[page]) + (state == 0 ? "folded" : state == 1 ? "docked" : "overlay");
                QTest::newRow(row.constData()) << page << state;
            }
        }
    }

    void settingsMenuNavigation()
    {
        QFETCH(int, page);
        QFETCH(int, railState);
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *list = window.findChild<QListWidget *>();
        auto *panel = gear->parentWidget();
        auto *dock = panel->parentWidget();
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        if (page == 1) {
            QTest::keyClick(&window, Qt::Key_3, Qt::ControlModifier);
            QVERIFY(window.m_cpuPage->isVisible());
        } else if (page == 2) {
            QTest::keyClick(&window, Qt::Key_4, Qt::ControlModifier);
            QVERIFY(window.m_memoryPage->isVisible());
        }
        if (railState == 1)
            window.resize(window.minimumWidth() + 300, window.height());
        if (railState)
            toggle->click();
        QCOMPARE(panel->parentWidget() != dock, railState == 2);
        QCOMPARE(gear->toolButtonStyle(), railState ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        QCOMPARE(gear->accessibleName(), u"Settings"_s);
        QCOMPARE(gear->toolTip(), railState ? QString() : u"Settings"_s);
        QVERIFY(panel->rect().marginsRemoved(panel->layout()->contentsMargins()).contains(gear->geometry()));
        QVERIFY(gear->geometry().bottom() == panel->height() - 1);
        QVERIFY(panel->height() >= dock->minimumSizeHint().height());
        QVERIFY(dock->minimumSizeHint().height() >=
                toggle->sizeHint().height() + gear->sizeHint().height() + list->sizeHintForRow(0) + list->sizeHintForRow(1));
        QCOMPARE(list->count(), 7);
        QVERIFY(dock->minimumSizeHint().height() >= toggle->sizeHint().height() + gear->sizeHint().height()
                + list->sizeHintForRow(0) + list->sizeHintForRow(1) + list->sizeHintForRow(2) + list->sizeHintForRow(3)
                + list->sizeHintForRow(4) + list->sizeHintForRow(5) + list->sizeHintForRow(6));
        QTRY_VERIFY(list->visualItemRect(list->item(1)).height() > 0);
        QVERIFY(list->visualItemRect(list->item(0)).top() >= 0);
        QVERIFY(list->visualItemRect(list->item(1)).bottom() < list->viewport()->height());
        QVERIFY(list->visualItemRect(list->item(2)).bottom() < list->viewport()->height());
        QVERIFY(list->visualItemRect(list->item(3)).bottom() < list->viewport()->height());
        QCOMPARE(list->item(3)->data(Qt::AccessibleTextRole).toString(), u"Memory"_s);
        QVERIFY(!list->item(3)->icon().isNull());
        QVERIFY(list->visualItemRect(list->item(4)).bottom() < list->viewport()->height());
        QVERIFY(!list->horizontalScrollBar()->isVisible());
        QVERIFY(!list->verticalScrollBar()->isVisible());

        QWidget *previous = page || railState == 2 ? static_cast<QWidget *>(list) : window.m_apps;
        if (previous == window.m_apps)
            window.m_apps->setCurrentIndex(window.m_apps->model()->index(0, 0));
        previous->setFocus();
        QVERIFY(previous->hasFocus());
        QVERIFY(!window.m_settingsMenu);
        QTest::keyClick(previous, Qt::Key_F10, Qt::ShiftModifier);
        QVERIFY(!window.m_settingsMenu);
        if (!page && railState != 2) {
            QTRY_VERIFY(window.m_applicationMenu && window.m_applicationMenu->isVisible());
            QTest::keyClick(window.m_applicationMenu, Qt::Key_Escape);
            QTRY_VERIFY(!window.m_applicationMenu->isVisible());
        } else {
            QVERIFY(!window.m_applicationMenu);
        }

        const QRect gearBefore = gear->geometry();
        const QRect panelBefore = panel->geometry();
        // Both openings use the same popup instance. The first open is by F10.
        for (bool keyboard : {true, false}) {
            if (keyboard)
                QTest::keyClick(previous, Qt::Key_F10);
            else
                QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
            auto *menu = window.m_settingsMenu;
            const QPoint gearTop = gear->mapToGlobal(QPoint());
            QCOMPARE(menu->mapToGlobal(QPoint()).x(), gearTop.x());
            QCOMPARE(menu->mapToGlobal(QPoint(0, menu->height())).y(), gearTop.y());
            QCOMPARE(gear->geometry(), gearBefore);
            QCOMPARE(panel->geometry(), panelBefore);
            QCOMPARE(panel->parentWidget() != dock, railState == 2);
            if (page) {
                auto *entry = menu->actions().first();
                auto *submenu = entry->menu();
                menu->setActiveAction(entry);
                QTest::keyClick(menu, Qt::Key_Right);
                QTRY_VERIFY(submenu->isVisible());
                QCOMPARE(panel->parentWidget() != dock, railState == 2);
                QTest::keyClick(submenu, Qt::Key_Escape);
                QTRY_VERIFY(!submenu->isVisible());
                QCloseEvent delayedClose;
                QSpontaneKeyEvent::setSpontaneous(&delayedClose);
                QApplication::instance()->notify(submenu->windowHandle(), &delayedClose);
                QCOMPARE(QApplication::activePopupWidget(), menu);
                QVERIFY(menu->isVisible());
                QCOMPARE(panel->parentWidget() != dock, railState == 2);
            }
            QTest::keyClick(menu, Qt::Key_Escape);
            QTRY_VERIFY(!menu->isVisible());
            QTRY_VERIFY((keyboard ? previous : gear)->hasFocus());
            QCOMPARE(panel->parentWidget() != dock, railState == 2);
        }
        if (railState == 2) {
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(window.m_settingsMenu->isVisible());
            auto *root = window.m_settingsMenu;
            auto *entry = root->actions().first();
            auto *submenu = entry->menu();
            if (page) {
                root->setActiveAction(entry);
                QTest::keyClick(root, Qt::Key_Right);
                QTRY_VERIFY(submenu->isVisible());
            }
            const auto outside = window.rect().bottomRight() - QPoint(4, 4);
            QTest::mouseClick(window.windowHandle(), Qt::LeftButton, {}, outside);
            QTRY_VERIFY(!window.m_settingsMenu->isVisible());
            QVERIFY(!submenu->isVisible());
            QTRY_COMPARE(panel->parentWidget(), dock);
        }
    }

    void settingsMenuIntervals()
    {
        using Interval = About::AboutWindow::CpuInterval;
        Fixture fixture;
        fixture.write(u"proc/stat"_s, "cpu 100 0 0 100\ncpu0 100 0 0 100\nintr 0\n");
        About::AboutWindow window(fixture.paths);
        window.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        window.m_timer->disconnect(&window); // Drive regular ticks explicitly.
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine && !window.m_refreshActive);
        QCOMPARE(window.m_cpuInterval, Interval::Inherit);
        window.selectPage(Window::Page::Cpu);
        QTRY_VERIFY(!window.m_refreshActive);
        fixture.write(u"proc/stat"_s, "cpu 125 0 0 175\ncpu0 125 0 0 175\nintr 0\n");
        window.refresh();
        QTRY_COMPARE(window.m_cpuHistory.size(), 1);
        window.setCpuInterval(Interval::FiveSeconds); // Before the first open.
        QTRY_VERIFY(!window.m_refreshActive);
        QVERIFY(!window.m_settingsMenu);

        const std::array intervals{Interval::HalfSecond, Interval::OneSecond, Interval::TwoSeconds,
                                   Interval::FiveSeconds, Interval::Paused};
        const std::array labels{u"0.5 seconds"_s, u"1 second"_s, u"2 seconds"_s,
                                u"5 seconds"_s, u"Paused"_s};
        // First reselect 5 s, then activate each choice through QMenu dispatch.
        for (int i : {3, 0, 1, 2, 3, 4}) {
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
            auto *root = window.m_settingsMenu;
            auto *entry = root->actions().first();
            auto *submenu = entry->menu();
            QCOMPARE(entry->text(), u"Update Interval"_s);
            QVERIFY(entry->isVisible());
            QVERIFY(root->actions()[1]->isVisible() && root->actions()[1]->isSeparator());
            root->setActiveAction(entry);
            QTest::keyClick(root, Qt::Key_Right);
            QTRY_VERIFY(submenu->isVisible());

            const auto items = submenu->actions();
            QCOMPARE(items.size(), 7);
            QCOMPARE(items.first()->text(), u"Default (2 seconds)"_s);
            QVERIFY(items[5]->isSeparator());
            auto *group = items[0]->actionGroup();
            QVERIFY(group && group->isExclusive());
            auto *accessible = QAccessible::queryAccessibleInterface(submenu);
            QVERIFY(accessible);
            QCOMPARE(accessible->childCount(), items.size());
            for (size_t j = 0; j < intervals.size(); ++j) {
                const int index = j == 4 ? 6 : int(j) + 1;
                auto *item = items[index];
                QVERIFY(item->isCheckable());
                QCOMPARE(item->actionGroup(), group);
                QCOMPARE(item->text(), labels[j]);
                QCOMPARE(accessible->child(index)->text(QAccessible::Name), labels[j]);
                QCOMPARE(item->isChecked(), window.m_cpuInterval == intervals[j]);
            }
            const bool same = window.m_cpuInterval == intervals[i];
            const auto timerId = window.m_timer->id();
            const auto token = window.m_stop.get_token();
            const auto previous = window.m_watcher.result();
            QVERIFY(previous.cpu);
            const auto sample = previous.cpu->sampleTime.monotonic;
            auto *choice = items[i == 4 ? 6 : i + 1];
            if (i % 2) {
                QTest::mouseClick(submenu, Qt::LeftButton, {}, submenu->actionGeometry(choice).center());
            } else {
                submenu->setActiveAction(choice);
                QTest::keyClick(submenu, Qt::Key_Return);
            }
            QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
            QCOMPARE(group->checkedAction(), choice);
            QCOMPARE(window.m_cpuInterval, intervals[i]);
            if (same) {
                QCOMPARE(window.m_timer->id(), timerId);
                QVERIFY(window.m_stop.get_token() == token);
                QVERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
                const auto unchanged = window.m_watcher.result();
                QVERIFY(unchanged.cpu);
                QCOMPARE(unchanged.cpu->sampleTime.monotonic, sample);
            } else if (intervals[i] == Interval::Paused) {
                QTRY_VERIFY(!window.m_refreshActive);
                QVERIFY(window.m_background && !window.m_samplingCadence && window.m_timer->isActive());
                QCOMPARE(window.m_timer->interval(), 2000);
            } else {
                QCOMPARE(window.m_timer->interval(), int(intervals[i]));
                QTRY_VERIFY(!window.m_refreshActive);
                QCOMPARE(window.m_watcher.result().task.kind, About::AboutWindow::SampleKind::Seed);
            }
            QCOMPARE(window.m_cpuHistory.size(), 1);
        }
        // QMenu closes before activating the action. A page switch during
        // that dismissal must invalidate the activation still in dispatch.
        QTest::mouseClick(gear, Qt::LeftButton);
        auto *root = window.m_settingsMenu;
        auto *entry = root->actions().first();
        auto *submenu = entry->menu();
        root->setActiveAction(entry);
        QTest::keyClick(root, Qt::Key_Right);
        QTRY_VERIFY(submenu->isVisible());
        auto *choice = submenu->actions().first();
        QSignalSpy triggered(choice, &QAction::triggered);
        connect(root, &QMenu::aboutToHide, &window, [&window] { window.selectPage(0); });
        submenu->setActiveAction(choice);
        QTest::keyClick(submenu, Qt::Key_Return);
        QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
        QCOMPARE(window.m_page, About::AboutWindow::Page::Applications);
        QCOMPARE(triggered.size(), 1);
        QCOMPARE(window.m_cpuInterval, Interval::Paused);

        About::AboutWindow fresh(fixture.paths);
        fresh.setPageInterval(Window::Page::Network, Window::PageInterval::Paused);
        QCOMPARE(fresh.m_cpuInterval, Interval::Inherit);
        QVERIFY(!fresh.m_settingsMenu);
    }

    void networkSettingsMenu_data()
    {
        QTest::addColumn<int>("railState");
        QTest::newRow("folded") << 0;
        QTest::newRow("docked") << 1;
        QTest::newRow("floating") << 2;
    }

    void networkSettingsMenu()
    {
        QFETCH(int, railState);
        using Page = Window::Page;
        using Interval = Window::PageInterval;
        constexpr std::array pages{Page::Applications, Page::Processes, Page::Cpu, Page::Memory, Page::Disk, Page::Network, Page::Gpu};
        constexpr std::array intervals{Interval::TwoSeconds, Interval::TwoSeconds, Interval::OneSecond,
                                       Interval::FiveSeconds, Interval::OneSecond, Interval::HalfSecond, Interval::TwoSeconds};
        constexpr std::array actionIndex{3, 3, 2, 4, 2, 1, 3};
        Fixture fixture;
        Window window(fixture.paths);
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        window.m_timer->disconnect(&window);
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        if (railState == 1) {
            window.resize(window.minimumWidth() + 300, window.height());
            toggle->click();
        }
        const auto open = [&] {
            if (railState == 2 && !window.m_overlay->isVisible())
                toggle->click();
            QCOMPARE(window.m_overlay->isVisible(), railState == 2);
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        };
        for (const auto page : pages)
            window.setPageInterval(page, intervals[int(page)]);

        for (const auto source : pages) {
            for (const auto target : pages) {
                if (source == target)
                    continue;
                for (const bool child : {false, true}) {
                    if (child && source < Page::Cpu)
                        continue;
                    window.selectPage(source);
                    QTRY_VERIFY(!window.m_refreshActive);
                    open();
                    auto *root = window.m_settingsMenu;
                    auto *entry = root->actions().first();
                    auto *submenu = entry->menu();
                    QVERIFY(submenu);
                    QCOMPARE(entry->isVisible(), source >= Page::Cpu);
                    QCOMPARE(root->actions()[1]->isVisible(), source >= Page::Cpu);
                    QCOMPARE(root->mapToGlobal(QPoint(0, root->height())), gear->mapToGlobal(QPoint()));
                    QVERIFY(window.m_screenshotAction->isVisible());
                    if (source >= Page::Cpu)
                        QVERIFY(submenu->actions()[actionIndex[int(source)]]->isChecked());
                    if (child) {
                        root->setActiveAction(entry);
                        QTest::keyClick(root, Qt::Key_Right);
                        QTRY_VERIFY(submenu->isVisible());
                    }
                    QTest::keyClick(child ? submenu : root, Qt::Key(Qt::Key_1 + int(target)), Qt::ControlModifier);
                    QCOMPARE(window.m_page, target);
                    QVERIFY(!root->isVisible() && !submenu->isVisible());

                    auto *lateChoice = submenu->actions().last();
                    QSignalSpy triggered(lateChoice, &QAction::triggered);
                    lateChoice->trigger();
                    QCOMPARE(triggered.size(), 1);
                    for (const auto page : pages)
                        QCOMPARE(window.pageInterval(page), intervals[int(page)]);
                }
            }
        }

        window.selectPage(Page::Gpu);
        QTRY_VERIFY(!window.m_refreshActive);
        open();
        auto *gpuMenu = window.m_settingsMenu->actions().first()->menu();
        const auto gpuTimer = window.m_timer->id();
        const auto gpuToken = window.m_stop.get_token();
        window.m_settingsMenu->setActiveAction(window.m_settingsMenu->actions().first());
        QTest::keyClick(window.m_settingsMenu, Qt::Key_Right);
        QTRY_VERIFY(gpuMenu->isVisible());
        gpuMenu->setActiveAction(gpuMenu->actions()[3]);
        QTest::keyClick(gpuMenu, Qt::Key_Return);
        QCOMPARE(window.m_timer->id(), gpuTimer);
        QVERIFY(gpuToken == window.m_stop.get_token() && !window.m_refreshActive);
        QVERIFY(!gpuMenu->isVisible() && !window.m_settingsMenu->isVisible());
        open();
        gpuMenu->actions()[4]->trigger();
        QTRY_VERIFY(!window.m_refreshActive);
        QCOMPARE(window.pageInterval(Page::Gpu), Interval::FiveSeconds);
        window.m_settingsMenu->hide();
        open();
        QVERIFY(gpuMenu->actions()[4]->isChecked());
        gpuMenu->actions()[3]->trigger();
        window.m_settingsMenu->hide();

        window.selectPage(Page::Network);
        QTRY_VERIFY(!window.m_refreshActive);
        open();
        auto *root = window.m_settingsMenu;
        auto *entry = root->actions().first();
        root->setActiveAction(entry);
        QTest::keyClick(root, Qt::Key_Right);
        auto *submenu = entry->menu();
        QTRY_VERIFY(submenu->isVisible());
        QTest::keyClick(submenu, Qt::Key_Escape);
        QTRY_VERIFY(!submenu->isVisible());
        QVERIFY(root->isVisible());
        QTest::keyClick(root, Qt::Key_Right);
        QTRY_VERIFY(submenu->isVisible());
        const auto token = window.m_stop.get_token();
        const auto timer = window.m_timer->id();
        submenu->setActiveAction(submenu->actions()[1]);
        QTest::keyClick(submenu, Qt::Key_Return);
        QTRY_VERIFY(!submenu->isVisible() && !root->isVisible());
        QCOMPARE(window.pageInterval(Page::Network), Interval::HalfSecond);
        QVERIFY(window.m_stop.get_token() == token);
        QCOMPARE(window.m_timer->id(), timer);
        QVERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);

        open();
        root->setActiveAction(entry);
        QTest::keyClick(root, Qt::Key_Right);
        QTRY_VERIFY(submenu->isVisible());
        auto *late = submenu->actions().last();
        QSignalSpy triggered(late, &QAction::triggered);
        const auto switchOnHide = connect(root, &QMenu::aboutToHide, &window, [&] {
            window.selectPage(Page::Memory);
        });
        submenu->setActiveAction(late);
        QTest::keyClick(submenu, Qt::Key_Return);
        disconnect(switchOnHide);
        QCOMPARE(window.m_page, Page::Memory);
        QCOMPARE(triggered.size(), 1);
        for (const auto page : pages)
            QCOMPARE(window.pageInterval(page), intervals[int(page)]);

        auto expected = intervals;
        for (const auto page : {Page::Cpu, Page::Memory, Page::Network, Page::Gpu}) {
            window.selectPage(page);
            settleSamples(window);
            open();
            QVERIFY(submenu->actions()[actionIndex[int(page)]]->isChecked());
            root->setActiveAction(entry);
            QTest::keyClick(root, Qt::Key_Right);
            QTRY_VERIFY(submenu->isVisible());
            submenu->setActiveAction(late);
            QTest::keyClick(submenu, Qt::Key_Return);
            settleSamples(window);
            QVERIFY(late->isChecked() && window.m_background);
            expected[int(page)] = Interval::Paused;
            for (const auto other : pages)
                QCOMPARE(window.pageInterval(other), expected[int(other)]);
        }
    }

    void settingsMenuPageSwitch_data()
    {
        QTest::addColumn<int>("railState");
        QTest::addColumn<bool>("keyboard");
        for (const auto &[state, name] : {std::pair{0, "folded"}, {1, "docked"}, {2, "floating"}}) {
            QTest::newRow(qPrintable(u"%1-shortcut"_s.arg(QLatin1StringView(name)))) << state << true;
            QTest::newRow(qPrintable(u"%1-rail"_s.arg(QLatin1StringView(name)))) << state << false;
        }
    }

    void settingsMenuPageSwitch()
    {
        QFETCH(int, railState);
        QFETCH(bool, keyboard);
        using Interval = About::AboutWindow::CpuInterval;
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *list = window.findChild<QListWidget *>();
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(window.m_machine);
        if (railState == 1) {
            window.resize(window.minimumWidth() + 300, window.height());
            toggle->click();
        }
        window.setCpuInterval(Interval::OneSecond);
        int appsHeight = 0;
        int cpuHeight = 0;
        // Apps root -> CPU, CPU root -> Apps, Apps root -> CPU,
        // CPU submenu -> Apps, then reopen Apps to verify its height again.
        for (int step = 0; step < 5; ++step) {
            const bool cpu = step % 2;
            if (railState == 2)
                toggle->click();
            QCOMPARE(window.m_overlay->isVisible(), railState == 2);
            QCOMPARE(gear->toolButtonStyle(), railState ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
            auto *root = window.m_settingsMenu;
            auto *entry = root->actions().first();
            auto *submenu = entry->menu();
            QCOMPARE(entry->isVisible(), cpu);
            QCOMPARE(root->actions()[1]->isVisible(), cpu);
            QCOMPARE(root->height(), root->sizeHint().height());
            QCOMPARE(root->mapToGlobal(QPoint(0, root->height())), gear->mapToGlobal(QPoint()));
            auto &height = cpu ? cpuHeight : appsHeight;
            if (height)
                QCOMPARE(root->height(), height);
            height = root->height();
            if (cpuHeight && appsHeight)
                QVERIFY(cpuHeight > appsHeight);
            if (step == 4)
                break;

            auto *popup = root;
            if (step == 3) {
                root->setActiveAction(entry);
                QTest::keyClick(root, Qt::Key_Right);
                QTRY_VERIFY(submenu->isVisible());
                QCOMPARE(QApplication::activePopupWidget(), submenu);
                QCOMPARE(window.m_overlay->isVisible(), railState == 2);
                popup = submenu;
            }
            if (keyboard) {
                // Key events are delivered to the popup which owns the grab.
                QTest::keyClick(popup, cpu ? Qt::Key_1 : Qt::Key_3, Qt::ControlModifier);
            } else {
                const auto next = list->visualItemRect(list->item(cpu ? 0 : int(Window::Page::Cpu)));
                QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, next.center());
            }
            QTRY_COMPARE(window.m_page, cpu ? About::AboutWindow::Page::Applications : About::AboutWindow::Page::Cpu);
            QTRY_VERIFY(!root->isVisible() && !submenu->isVisible());
            QVERIFY(!window.m_overlay->isVisible());
            QCOMPARE(gear->toolButtonStyle(), railState == 1 ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
            // Emulate an activation that was already dispatched by Qt.
            submenu->actions().last()->trigger();
            QCOMPARE(window.m_cpuInterval, Interval::OneSecond);
        }
    }

    void applicationContextMenu()
    {
        EndTaskFixture fixture;
        for (int i = 0; i < 15; ++i) {
            fixture.app(u"app%1"_s.arg(i), 100 + i, "App " + QByteArray::number(i));
            fixture.pss(100 + i, 128);
        }
        About::AboutWindow window(fixture.paths);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        window.show();
        window.activateWindow();
        auto *tree = window.m_apps;
        auto *model = tree->model();
        auto *selection = tree->selectionModel();
        QTRY_COMPARE(model->rowCount(), 16);
        QVERIFY(!window.m_applicationMenu);
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QTest::keyClick(tree, Qt::Key_Menu);
        QTest::keyClick(tree, Qt::Key_F10, Qt::ShiftModifier);
        requestContextMenu(tree, {}, QContextMenuEvent::Keyboard);
        QVERIFY(!window.m_applicationMenu);

        const auto row = model->index(1, 0);
        tree->setCurrentIndex(model->index(0, 0));
        const QPoint pos = tree->visualRect(row.siblingAtColumn(2)).center();
        QVERIFY(tree->viewport()->rect().contains(pos));
        const QPoint windowPos = tree->viewport()->mapTo(&window, pos);
        QTest::mousePress(window.windowHandle(), Qt::RightButton, {}, windowPos);
        QVERIFY(QApplication::mouseButtons() & Qt::RightButton);
        requestContextMenu(tree, pos);
        QTest::mouseRelease(window.windowHandle(), Qt::RightButton, {}, windowPos);
        QTRY_VERIFY(window.m_applicationMenu && window.m_applicationMenu->isVisible());
        auto *popup = window.m_applicationMenu;
        QCOMPARE(tree->currentIndex(), row);
        QCOMPARE(selection->selectedRows(), QModelIndexList{row});
        QCOMPARE(popup->actions(), (QList<QAction *>{window.m_closeApplication, window.m_endTask}));
        QCOMPARE(popup->pos(), tree->viewport()->mapToGlobal(pos));
        QVERIFY(window.m_closeApplication->isEnabled());
        QVERIFY(window.m_endTask->isEnabled());
        QVERIFY(!window.m_tasks);
        QSignalSpy shows(popup, &QMenu::aboutToShow);
        QTest::keyClick(popup, Qt::Key_Escape);
        QTRY_VERIFY(!window.m_applicationMenuRow);

        const auto system = model->index(model->rowCount() - 1, 0);
        tree->scrollTo(system);
        requestContextMenu(tree, tree->visualRect(system).center());
        QVERIFY(popup->isVisible());
        QCOMPARE(selection->selectedRows(), QModelIndexList{system});
        QVERIFY(!window.m_closeApplication->isEnabled());
        QVERIFY(!window.m_endTask->isEnabled());
        QTest::keyClick(popup, Qt::Key_Escape);
        QTRY_VERIFY(!window.m_applicationMenuRow);

        tree->scrollToTop();
        QVERIFY(!tree->viewport()->rect().intersects(tree->visualRect(system)));
        window.activateWindow();
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QTest::keyClick(tree, Qt::Key_Menu);
        QVERIFY(popup->isVisible());
        const auto visibleRow = [&] { return tree->visualRect(system).intersected(tree->viewport()->rect()); };
        QVERIFY(!visibleRow().isEmpty());
        QCOMPARE(popup->pos(), tree->viewport()->mapToGlobal(visibleRow().bottomLeft()));
        requestContextMenu(tree, {}, QContextMenuEvent::Keyboard);
        QCOMPARE(shows.size(), 2);
        QTest::keyClick(popup, Qt::Key_Escape);
        QTRY_VERIFY(!window.m_applicationMenuRow);

        tree->scrollToTop();
        QVERIFY(!tree->viewport()->rect().intersects(tree->visualRect(system)));
        window.activateWindow();
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QTest::keyClick(tree, Qt::Key_F10, Qt::ShiftModifier);
        QVERIFY(popup->isVisible());
        QVERIFY(!visibleRow().isEmpty());
        QCOMPARE(popup->pos(), tree->viewport()->mapToGlobal(visibleRow().bottomLeft()));
        popup->hide();
        QTRY_VERIFY(!window.m_applicationMenuRow);
        window.activateWindow();
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        requestContextMenu(tree, {}, QContextMenuEvent::Keyboard);
        QVERIFY(popup->isVisible());
        QCOMPARE(shows.size(), 4);
        popup->hide();
        QTRY_VERIFY(!window.m_applicationMenuRow);

        window.resize(window.width(), window.height() + 500);
        QTRY_VERIFY(tree->viewport()->rect().bottom() > tree->visualRect(system).bottom());
        const QPoint empty(10, tree->visualRect(system).bottom() + 1);
        QVERIFY(!tree->indexAt(empty).isValid());
        requestContextMenu(tree, empty);
        QVERIFY(!popup->isVisible());
        QCOMPARE(selection->selectedRows(), QModelIndexList{system});
        QCOMPARE(shows.size(), 4);
    }

    void applicationMenuDispatch()
    {
        const auto executable = QFileInfo(QStandardPaths::findExecutable(u"sleep"_s)).canonicalFilePath();
        QVERIFY(!executable.isEmpty());
        const bool hadDisplay = qEnvironmentVariableIsSet("DISPLAY");
        const auto previousDisplay = qgetenv("DISPLAY");
        const auto restoreDisplay = qScopeGuard([&] {
            if (hadDisplay)
                qputenv("DISPLAY", previousDisplay);
            else
                qunsetenv("DISPLAY");
        });
        const QByteArray display = ":ptm-menu-" + QByteArray::number(getpid());
        qputenv("DISPLAY", display);
        QProcess editorProcess;
        QProcess neighborProcess;
        const auto cleanup = qScopeGuard([&] {
            for (auto *child : {&editorProcess, &neighborProcess}) {
                if (child->state() != QProcess::NotRunning) {
                    child->kill();
                    child->waitForFinished();
                }
            }
        });
        for (auto *child : {&editorProcess, &neighborProcess}) {
            child->start(executable, {u"30"_s});
            QVERIFY(child->waitForStarted());
        }
        const auto appFor = [&](const QProcess &child, const QString &name) {
            const auto pid = QString::number(child.processId());
            About::AppMemory app;
            app.id = name.toLower();
            app.name = name;
            app.pids.insert(pid);
            app.controlExecutables.insert(pid, executable);
            return app;
        };
        const auto editor = appFor(editorProcess, u"Editor"_s);
        const auto neighbor = appFor(neighborProcess, u"Neighbor"_s);
        About::AppMemory system;
        system.name = u"System"_s;

        Fixture fixture;
        fixture.paths.root = u"/"_s;
        TestWindowTasks taskSource;
        About::AboutWindow window(fixture.paths);
        window.m_taskPlugin = &taskSource;
        window.m_timer->disconnect(&window);
        auto source = About::systemEndTaskSource(About::systemPaths());
        source.attributedPids = {}; // The apps below have no desktop entries.
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(source);
        window.show();
        window.activateWindow();
        QTRY_VERIFY(window.m_timer->isActive() && !window.m_refreshActive && !window.m_immediateSamplePending);
        const auto publish = [&](const QList<About::AppMemory> &apps) {
            // Never replace the watcher while a history task still owns the buffers.
            settleSamples(window);
            QVERIFY(!window.m_refreshActive);
            About::AboutWindow::Refresh refresh{};
            refresh.task.page = About::AboutWindow::Page::Applications;
            refresh.memory.emplace().apps = apps;
            window.m_refreshActive = true;
            window.m_watcher.setFuture(QtFuture::makeReadyValueFuture(std::move(refresh)));
            settleSamples(window);
            QCOMPARE(window.m_apps->model()->rowCount(), apps.size());
        };
        publish({editor, neighbor, system});
        auto *tree = window.m_apps;
        auto *model = tree->model();
        const QPersistentModelIndex left(model->index(0, 0));
        const QPersistentModelIndex right(model->index(1, 0));
        const QPersistentModelIndex systemRow(model->index(2, 0));
        QCOMPARE(left.data().toString(), editor.name);
        QCOMPARE(right.data().toString(), neighbor.name);
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        requestContextMenu(tree, tree->visualRect(left).center());
        auto *popup = window.m_applicationMenu;
        QVERIFY(popup && popup->isVisible());
        QVERIFY(!taskSource.model);
        auto *end = window.m_endTask;
        auto *close = window.m_closeApplication;
        QVERIFY(close->isEnabled() && end->isEnabled());
        taskSource.onCreate = [&] {
            taskSource.add(neighbor);
            taskSource.add(editor);
        };
        QSignalSpy endTriggers(end, &QAction::triggered);

        QTest::keyClick(popup, Qt::Key_Delete);
        QCOMPARE(endTriggers.size(), 0);
        QTest::mouseClick(popup, Qt::LeftButton, {}, popup->actionGeometry(close).center());
        QTRY_COMPARE(taskSource.closed, editor.pids.values());
        window.cancelClose(editor.id);
        taskSource.closed.clear();
        QTRY_VERIFY(!window.m_applicationMenuRow);

        // Sort swaps the row numbers while preserving the selected app.
        requestContextMenu(tree, tree->visualRect(left).center());
        QVERIFY(popup->isVisible());
        window.headerClicked(0);
        QVERIFY(popup->isVisible());
        QCOMPARE(left.row(), 2);
        QCOMPARE(tree->selectionModel()->selectedRows(), QModelIndexList{left});

        window.headerClicked(1);
        auto sampledEditor = editor;
        auto sampledNeighbor = neighbor;
        auto sampledSystem = system;
        sampledEditor.cpuPercent = 60;
        sampledNeighbor.cpuPercent = 90;
        sampledSystem.cpuPercent = 30;
        publish({sampledEditor, sampledNeighbor, sampledSystem});
        QCOMPARE(left.row(), 1);
        QVERIFY(popup->isVisible());

        QSignalSpy moves(model, &QAbstractItemModel::rowsMoved);
        sampledSystem.cpuPercent = 95;
        publish({sampledEditor, sampledNeighbor, sampledSystem});
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves.first().at(1).toInt(), 2); // System moves ahead of the pinned app.
        QCOMPARE(left.row(), 2);
        QVERIFY(popup->isVisible());

        moves.clear();
        sampledEditor.cpuPercent = 100;
        publish({sampledEditor, sampledNeighbor, sampledSystem});
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves.first().at(1).toInt(), 2); // The pinned app moves to the top.
        QCOMPARE(left.row(), 0);
        QCOMPARE(tree->selectionModel()->selectedRows(), QModelIndexList{left});
        QVERIFY(popup->isVisible());
        QTest::mouseClick(popup, Qt::LeftButton, {}, popup->actionGeometry(close).center());
        QTRY_COMPARE(taskSource.closed, editor.pids.values());
        window.cancelClose(editor.id);
        taskSource.closed.clear();
        QTRY_VERIFY(!window.m_applicationMenuRow);
        window.headerClicked(0);
        window.headerClicked(0); // Descending name order for the removal cases below.

        // Removing an app leaves another eligible row in the table.
        requestContextMenu(tree, tree->visualRect(left).center());
        QVERIFY(popup->isVisible());
        publish({neighbor, system});
        QVERIFY(!popup->isVisible());
        QVERIFY(!left.isValid());
        QVERIFY(right.isValid());
        QVERIFY(tree->selectionModel()->selectedRows().isEmpty());
        QTRY_VERIFY(!window.m_applicationMenuRow);

        publish({editor, neighbor, system});
        const auto restored = model->index(2, 0);
        QCOMPARE(restored.data().toString(), editor.name);
        requestContextMenu(tree, tree->visualRect(restored).center());
        QVERIFY(popup->isVisible());
        tree->setCurrentIndex(right);
        QVERIFY(!popup->isVisible());
        QVERIFY(!window.m_tasks);
        QVERIFY(close->isEnabled() && end->isEnabled());
        close->trigger();
        end->trigger();
        QVERIFY(taskSource.closed.isEmpty());
        QVERIFY(window.m_closes.isEmpty());
        QVERIFY(!window.m_endingTask);
        QTRY_VERIFY(!window.m_applicationMenuRow);

        // Qt hides the menu before emitting triggered(). Change selection
        // in that gap and exercise the guards with Qt's own menu dispatch.
        for (auto *action : {close, end}) {
            requestContextMenu(tree, tree->visualRect(restored).center());
            QVERIFY(popup->isVisible());
            QSignalSpy triggered(action, &QAction::triggered);
            connect(popup, &QMenu::aboutToHide, &window, [&] {
                tree->setCurrentIndex(right);
                // Process a queued event before QMenu resumes dispatch.
                QCoreApplication::processEvents();
            }, Qt::SingleShotConnection);
            QTest::mouseClick(popup, Qt::LeftButton, {}, popup->actionGeometry(action).center());
            QCOMPARE(triggered.size(), 1);
            QVERIFY(taskSource.closed.isEmpty());
            QVERIFY(window.m_closes.isEmpty());
            QVERIFY(!window.m_endingTask);
            QTRY_VERIFY(!window.m_applicationMenuRow);
        }

        requestContextMenu(tree, tree->visualRect(restored).center());
        QTest::mouseClick(popup, Qt::LeftButton, {}, popup->actionGeometry(end).center());
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *confirm = window.findChild<QMessageBox *>();
        QVERIFY(confirm->text().startsWith(u"End Editor?"_s));
        QCOMPARE(confirm->defaultButton(), confirm->button(QMessageBox::Cancel));
        const int before = endTriggers.size();
        QTest::keyClick(confirm, Qt::Key_Delete);
        QCOMPARE(endTriggers.size(), before);
        confirm->button(QMessageBox::Cancel)->click();
        QTRY_VERIFY(!window.findChild<QMessageBox *>());
        QCOMPARE(editorProcess.state(), QProcess::Running);

        window.activateWindow();
        window.toggleRail();
        QVERIFY(window.m_overlay->isVisible());
        auto *rail = window.findChild<QListWidget *>();
        QTRY_VERIFY(rail->hasFocus());
        QTest::keyClick(rail, Qt::Key_Delete);
        QCOMPARE(endTriggers.size(), before);
        window.closeOverlay();
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QKeyEvent repeated(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier, {}, true);
        QApplication::sendEvent(tree, &repeated);
        tree->setCurrentIndex(systemRow);
        QCOMPARE(tree->currentIndex().data().toString(), system.name);
        QTest::keyClick(tree, Qt::Key_Delete);
        tree->selectionModel()->clearSelection();
        QTest::keyClick(tree, Qt::Key_Delete);
        QCOMPARE(endTriggers.size(), before);
        QVERIFY(!window.m_endingTask);

        tree->setCurrentIndex(restored);
        QVERIFY(!window.m_tasks);
        QVERIFY(end->isEnabled());
        QTest::keyClick(tree, Qt::Key_Delete);
        QCOMPARE(endTriggers.size(), before + 1);
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        confirm = window.findChild<QMessageBox *>();
        QVERIFY(confirm->text().startsWith(u"End Editor?"_s));
        for (auto *button : confirm->buttons())
            if (confirm->buttonRole(button) == QMessageBox::DestructiveRole)
                button->click();
        QTRY_COMPARE(editorProcess.state(), QProcess::NotRunning);
        QCOMPARE(neighborProcess.state(), QProcess::Running);
        QTRY_VERIFY(!window.m_endingTask);
    }

    void resizesHorizontally()
    {
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // Let the first snapshot and the compositor's opening configure land
        // before measuring a user resize away from that opening geometry.
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        QGuiApplication::sync();
        const int floor = window.minimumWidth();
        QVERIFY(floor > 0);
        QCOMPARE(window.maximumWidth(), QWIDGETSIZE_MAX);
        const int opening = window.width();
        auto *rail = window.findChild<QListWidget *>()->parentWidget()->parentWidget();
        // Opens collapsed at the floor: the page gets the width the window had
        // before the rail existed.
        QCOMPARE(opening, floor);
        QCOMPARE(rail->width(), rail->minimumSizeHint().width());

        auto *header = window.findChild<QTreeView *>()->header();
        QCOMPARE(header->count(), 4);
        const int applicationColumn = header->sectionSize(0);
        const int cpuColumn = header->sectionSize(1);
        const int memoryColumn = header->sectionSize(2);
        const int shareColumn = header->sectionSize(3);
        window.resize(opening + 300, window.height());
        QTRY_COMPARE(window.width(), opening + 300);
        QTRY_COMPARE(header->sectionSize(0), applicationColumn + 300);
        QCOMPARE(header->sectionSize(1), cpuColumn);
        QCOMPARE(header->sectionSize(2), memoryColumn);
        QCOMPARE(header->sectionSize(3), shareColumn);

        window.resize(floor - 100, window.height());
        QTRY_COMPARE(window.width(), floor);
        QTRY_COMPARE(header->sectionSize(0), applicationColumn);

        const QFont originalFont = window.font();
        QFont largerFont = originalFont;
        largerFont.setPixelSize(QFontInfo(originalFont).pixelSize() + 30);
        window.setFont(largerFont);
        QTRY_VERIFY(window.minimumWidth() > floor);
        QCOMPARE(window.width(), window.minimumWidth());
        // #56: the rail measures its names in the window's font, not only the
        // application's: opened by hand, "Applications" fits unclipped.
        auto *list = window.findChild<QListWidget *>();
        window.findChild<QToolButton *>(u"navigationToggle"_s)->click();
        QTRY_COMPARE(list->item(0)->text(), u"Applications"_s);
        QVERIFY(list->viewport()->width() >= list->sizeHintForColumn(0));
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        QVERIFY(gear->width() >= gear->sizeHint().width());
        QTest::keyClick(list, Qt::Key_Escape);
        QTRY_VERIFY(list->item(0)->text().isEmpty());
        const int wideWidth = window.minimumWidth() + 100;
        window.resize(wideWidth, window.height());
        window.setFont(originalFont);
        QTRY_COMPARE(window.minimumWidth(), floor);
        QCOMPARE(window.width(), wideWidth);
    }

    void navigationRail()
    {
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        auto *pages = window.findChild<QStackedWidget *>();
        auto *list = window.findChild<QListWidget *>();
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *panel = list->parentWidget();
        auto *dock = panel->parentWidget();
        auto *grip = window.findChild<QSizeGrip *>();
        QCOMPARE(pages->count(), 1);
        QCOMPARE(pages->currentIndex(), 0);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        QCoreApplication::processEvents();
        const auto resizeTo = [&](int width) { window.resize(width, window.height()); };
        // Opens collapsed at the minimum width, and stays collapsed when
        // widened: starting collapsed counts as folding by hand.
        QCOMPARE(window.width(), window.minimumWidth());
        QCOMPARE(dock->width(), dock->minimumSizeHint().width());
        QVERIFY(list->item(0)->text().isEmpty());
        QCOMPARE(list->item(0)->toolTip(), u"Applications"_s);
        const int pageWidth = window.minimumWidth() - dock->minimumSizeHint().width();
        resizeTo(window.minimumWidth() + 300);
        QTRY_COMPARE(window.width(), window.minimumWidth() + 300);
        QVERIFY(list->item(0)->text().isEmpty());
        toggle->click(); // wide enough: opens docked
        QTRY_COMPARE(list->item(0)->text(), u"Applications"_s);
        QVERIFY(panel->parentWidget() == dock);
        QTRY_VERIFY(dock->width() > dock->minimumSizeHint().width());
        const int threshold = pageWidth + dock->width();
        QCOMPARE(window.minimumWidth(), pageWidth + dock->minimumSizeHint().width());
        QVERIFY(window.layout()->minimumSize().width() <= window.minimumWidth());
        QVERIFY(!pages->isAncestorOf(grip));
        // #51: the rail draws on the window colour and leaves a gap to the page.
        QVERIFY(!list->viewport()->autoFillBackground());
        QVERIFY(panel->autoFillBackground());
        const int gap = dock->width() - panel->width();
        QVERIFY(gap > 0);
        QVERIFY(panel->geometry().right() < pages->mapTo(&window, QPoint()).x());
        const int dockedPanelWidth = panel->width();
        resizeTo(threshold - 1);
        QTRY_VERIFY(list->item(0)->text().isEmpty());
        QCOMPARE(list->item(0)->toolTip(), u"Applications"_s);
        QCOMPARE(list->item(2)->data(Qt::AccessibleTextRole).toString(), u"CPU"_s);
        resizeTo(threshold + 16);
        QVERIFY(list->item(0)->text().isEmpty());
        resizeTo(threshold + 17);
        QTRY_COMPARE(list->item(0)->text(), u"Applications"_s);
        toggle->click();
        resizeTo(threshold + 300);
        QVERIFY(list->item(0)->text().isEmpty());
        toggle->click();
        QCOMPARE(list->item(0)->text(), u"Applications"_s);
        resizeTo(window.minimumWidth());
        QTRY_COMPARE(dock->width(), dock->minimumSizeHint().width());
        QCOMPARE(window.width(), pageWidth + dock->width());
        const auto pageRect = pages->geometry();
        const auto narrowSize = window.size();
        for (int dismissal = 0; dismissal < 3; ++dismissal) {
            toggle->click();
            auto *overlay = panel->parentWidget();
            QVERIFY(overlay != dock);
            QTRY_VERIFY(list->hasFocus());
            QCOMPARE(list->item(0)->text(), u"Applications"_s);
            QCOMPARE(panel->width(), dockedPanelWidth + 1); // #52: plus its one-pixel edge
            QCOMPARE(panel->layout()->contentsMargins().right(), 1);
            QCOMPARE(pages->geometry(), pageRect);
            if (dismissal == 0)
                QTest::keyClick(list, Qt::Key_Escape);
            else if (dismissal == 1)
                QTest::mouseClick(overlay, Qt::LeftButton, {}, overlay->rect().bottomRight());
            else
                QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(2)).center());
            QTRY_COMPARE(panel->parentWidget(), dock);
            QCOMPARE(panel->layout()->contentsMargins().right(), 0);
            QTRY_VERIFY(toggle->hasFocus());
            QCOMPARE(window.size(), narrowSize);
            QCOMPARE(pages->geometry(), pageRect);
        }
        QCOMPARE(pages->count(), 2);
        QCOMPARE(pages->currentIndex(), 1);
        QVERIFY(grip->isVisible());
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        // #53: focus leaving the open overlay (Tab into the covered page)
        // closes it and stays where it went.
        pages->setCurrentIndex(0);
        list->setCurrentRow(0);
        toggle->click();
        QTRY_VERIFY(list->hasFocus());
        QTest::keyClick(list, Qt::Key_Tab);
        QTRY_VERIFY(gear->hasFocus());
        QTest::keyClick(gear, Qt::Key_Backtab);
        QTRY_VERIFY(list->hasFocus());
        QTest::keyClick(list, Qt::Key_Tab);
        QTRY_VERIFY(gear->hasFocus());
        QTest::keyClick(gear, Qt::Key_Tab);
        QTRY_COMPARE(panel->parentWidget(), dock);
        auto *focused = QApplication::focusWidget();
        QVERIFY(focused);
        QVERIFY(pages->isAncestorOf(focused)); // focus went on into the page and stayed there
        QCOMPARE(window.size(), narrowSize);
        list->setCurrentRow(int(Window::Page::Cpu));
        QCOMPARE(pages->currentIndex(), 1);
        QTest::keyClick(toggle, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(pages->currentIndex(), 0);
        QTest::keyClick(toggle, Qt::Key_3, Qt::ControlModifier);
        QTRY_COMPARE(pages->currentIndex(), 1);
        QCOMPARE(pages->count(), 2);

        // #54: keyboard focus landing on the window itself closes the overlay
        // too: Tab past Settings on CPU, Shift+Tab past ≡ on Applications.
        const auto openOverlay = [&] {
            toggle->click();
            return list->hasFocus() && panel->parentWidget() != dock;
        };
        QVERIFY(openOverlay());
        QTest::keyClick(list, Qt::Key_Tab);
        QTRY_VERIFY(gear->hasFocus());
        QTest::keyClick(gear, Qt::Key_Tab);
        QTRY_COMPARE(panel->parentWidget(), dock);
        QVERIFY(!panel->isAncestorOf(QApplication::focusWidget()));
        QCOMPARE(pages->currentIndex(), 1);
        QTest::keyClick(&window, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(pages->currentIndex(), 0);
        QVERIFY(openOverlay());
        QTest::keyClick(list, Qt::Key_Backtab);
        QTRY_VERIFY(toggle->hasFocus());
        QVERIFY(panel->parentWidget() != dock); // ≡ is inside the overlay
        QTest::keyClick(toggle, Qt::Key_Backtab);
        QTRY_COMPARE(panel->parentWidget(), dock);
        QVERIFY(!panel->isAncestorOf(QApplication::focusWidget()));
        // ... and so does the window losing activation; focus comes back to ≡.
        QVERIFY(openOverlay());
        QTest::keyClick(list, Qt::Key_F10);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        QWidget other;
        other.show();
        other.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        QTRY_VERIFY(!window.m_settingsMenu->isVisible());
        QTRY_COMPARE(panel->parentWidget(), dock);
        other.close();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_VERIFY(toggle->hasFocus());
        QCOMPARE(window.size(), narrowSize);

        // #55: an overlay opened while folded by hand (as at launch) docks
        // once the window is wide enough for the rail.
        resizeTo(threshold + 17);
        QTRY_COMPARE(list->item(0)->text(), u"Applications"_s);
        toggle->click(); // fold by hand
        QVERIFY(list->item(0)->text().isEmpty());
        resizeTo(window.minimumWidth());
        QTRY_COMPARE(window.width(), window.minimumWidth());
        QVERIFY(openOverlay());
        QTest::keyClick(list, Qt::Key_F10);
        QTRY_VERIFY(window.m_settingsMenu->isVisible());
        resizeTo(threshold);
        QTRY_VERIFY(!window.m_settingsMenu->isVisible());
        QTRY_COMPARE(panel->parentWidget(), dock);
        QCOMPARE(list->item(0)->text(), u"Applications"_s);
        QTRY_COMPARE(panel->width(), dockedPanelWidth);
        resizeTo(threshold - 1); // and it folds again like any unfolded rail
        QTRY_VERIFY(list->item(0)->text().isEmpty());
    }

    void settingsMenuHoverBack_data()
    {
        QTest::addColumn<int>("page");
        QTest::addColumn<int>("railState");
        QTest::addColumn<QByteArray>("path");
        for (const int page : {int(Window::Page::Cpu), int(Window::Page::Memory), int(Window::Page::Network), int(Window::Page::Gpu), -1}) {
            for (int rail = 0; rail < 3; ++rail) {
                for (const QByteArray &path : {QByteArray("delayed"), QByteArray("quick"), QByteArray("leave-both")}) {
                    const auto name = QByteArray(page == -1 ? "intel-" : page == int(Window::Page::Cpu) ? "cpu-" : page == int(Window::Page::Memory) ? "memory-" :
                                                page == int(Window::Page::Gpu) ? "gpu-" : "network-")
                        + (rail == 0 ? "folded-" : rail == 1 ? "docked-" : "floating-") + path;
                    QTest::newRow(name.constData()) << page << rail << path;
                }
            }
        }
    }

    void settingsMenuHoverBack()
    {
        QFETCH(int, page);
        QFETCH(int, railState);
        QFETCH(QByteArray, path);
        class HoverStyle final : public QProxyStyle
        {
        public:
            explicit HoverStyle(bool quick) : QProxyStyle(u"Fusion"_s), m_quick(quick) {}

            int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                          QStyleHintReturn *result) const override
            {
                switch (hint) {
                case SH_Menu_SubMenuPopupDelay: return 20;
                case SH_Menu_SubMenuSloppyCloseTimeout: return 250;
                case SH_Menu_SubMenuResetWhenReenteringParent: return m_quick;
                case SH_Menu_SubMenuSloppySelectOtherActions: return 1;
                case SH_Menu_SubMenuUniDirection:
                case SH_Menu_SubMenuDontStartSloppyOnLeave: return 0;
                default: return QProxyStyle::styleHint(hint, option, widget, result);
                }
            }

        private:
            const bool m_quick;
        };
        const auto previousStyle = QApplication::style()->name();
        // QMenu reads the sloppy-menu style hints in its constructor.
        QApplication::setStyle(new HoverStyle(path == "quick"));
        const auto restoreStyle = qScopeGuard([&] { QApplication::setStyle(previousStyle); });

        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *list = window.findChild<QListWidget *>();
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const int offset = page == -1;
        if (offset) {
            QTRY_VERIFY(!window.m_refreshActive);
            window.setPageInterval(Window::Page::Gpu, Window::PageInterval::Paused);
            window.selectPage(Window::Page::Gpu);
            About::GpuInfo card;
            card.driver = u"i915"_s;
            window.m_gpuPage->setCards({card});
        } else {
            window.selectPage(page);
        }
        if (railState == 1)
            window.resize(window.minimumWidth() + 300, window.height());
        if (railState)
            toggle->click();
        QCOMPARE(window.m_overlay->isVisible(), railState == 2);
        list->setFocus();
        const auto outside = window.rect().bottomRight() - QPoint(20, 20);
        QTest::mouseMove(&window, outside);
        QTest::keyClick(list, Qt::Key_F10);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        auto *root = window.m_settingsMenu;
        auto *entry = root->actions().at(0 + offset);
        auto *hovered = root->actions().at(2 + offset); // Take Screenshot
        auto *submenu = entry->menu();
        QVERIFY(submenu);

        const auto moveAcross = [](QMenu *menu, QAction *action) {
            const auto center = menu->actionGeometry(action).center();
            QTest::mouseMove(menu, center - QPoint(5, 0));
            QTest::mouseMove(menu, center + QPoint(5, 0));
        };
        moveAcross(root, entry);
        QTRY_VERIFY(submenu->isVisible());
        moveAcross(submenu, submenu->actions().first());
        QTRY_COMPARE(submenu->activeAction(), submenu->actions().first());

        if (path == "leave-both") {
            QTest::mouseMove(&window, outside);
        } else {
            if (path == "quick") {
                // Offscreen popup grabs route moves to the child. Deliver
                // the parent enter that triggers Qt's immediate return.
                const auto pos = root->actionGeometry(hovered).center();
                QEnterEvent enter(pos, pos, root->mapToGlobal(pos));
                QApplication::sendEvent(root, &enter);
                QVERIFY(!submenu->isVisible());
                QVERIFY(root->isVisible());
            }
            moveAcross(root, hovered);
            if (path == "delayed")
                QVERIFY(submenu->isVisible());
        }
        QTRY_VERIFY(!submenu->isVisible());
        QVERIFY(root->isVisible());
        if (path != "leave-both")
            QCOMPARE(root->activeAction(), hovered);
        QCOMPARE(window.m_overlay->isVisible(), railState == 2);
    }

    void settingsMenuMouseMoveDismissesSubmenu_data()
    {
        QTest::addColumn<int>("page");
        QTest::addColumn<int>("railState");
        QTest::addColumn<bool>("directional");
        for (const int page : {int(Window::Page::Cpu), int(Window::Page::Memory), int(Window::Page::Network), int(Window::Page::Gpu), -1}) {
            for (int rail = 0; rail < 3; ++rail) {
                for (const bool directional : {false, true}) {
                    const auto name = QByteArray(page == -1 ? "intel-" : page == int(Window::Page::Cpu) ? "cpu-" : page == int(Window::Page::Memory) ? "memory-" :
                                                page == int(Window::Page::Gpu) ? "gpu-" : "network-")
                        + (rail == 0 ? "folded-" : rail == 1 ? "docked-" : "floating-")
                        + (directional ? "directional" : "separator");
                    QTest::newRow(name.constData()) << page << rail << directional;
                }
            }
        }
    }

    void settingsMenuMouseMoveDismissesSubmenu()
    {
        QFETCH(int, page);
        QFETCH(int, railState);
        QFETCH(bool, directional);
        class MouseMoveStyle final : public QProxyStyle
        {
        public:
            explicit MouseMoveStyle(bool directional) : QProxyStyle(u"Fusion"_s), m_directional(directional) {}

            int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                          QStyleHintReturn *result) const override
            {
                switch (hint) {
                case SH_Menu_SubMenuUniDirection: return m_directional;
                case SH_Menu_SubMenuUniDirectionFailCount:
                case SH_Menu_SubMenuSloppySelectOtherActions:
                case SH_Menu_SubMenuResetWhenReenteringParent: return 0;
                case SH_Menu_SubMenuDontStartSloppyOnLeave: return 1;
                default: return QProxyStyle::styleHint(hint, option, widget, result);
                }
            }

        private:
            const bool m_directional;
        };
        const auto previousStyle = QApplication::style()->name();
        QApplication::setStyle(new MouseMoveStyle(directional));
        const auto restoreStyle = qScopeGuard([&] { QApplication::setStyle(previousStyle); });

        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        window.m_makeNetworkCollector = [] { return std::unique_ptr<About::NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<About::NetworkWatcher>{}; };
        window.setLayoutDirection(Qt::LeftToRight);
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *list = window.findChild<QListWidget *>();
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const int offset = page == -1;
        if (offset) {
            QTRY_VERIFY(!window.m_refreshActive);
            window.setPageInterval(Window::Page::Gpu, Window::PageInterval::Paused);
            window.selectPage(Window::Page::Gpu);
            About::GpuInfo card;
            card.driver = u"i915"_s;
            window.m_gpuPage->setCards({card});
        } else {
            window.selectPage(page);
        }
        if (railState == 1)
            window.resize(window.minimumWidth() + 300, window.height());
        if (railState)
            toggle->click();
        QCOMPARE(window.m_overlay->isVisible(), railState == 2);
        list->setFocus();
        QTest::mouseMove(&window, window.rect().bottomRight() - QPoint(20, 20));
        QTest::keyClick(list, Qt::Key_F10);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        auto *root = window.m_settingsMenu;
        auto *entry = root->actions().at(0 + offset);
        auto *submenu = entry->menu();
        QVERIFY(submenu);
        root->setActiveAction(entry);
        QTest::keyClick(root, Qt::Key_Right);
        QTRY_VERIFY(submenu->isVisible());
        QCOMPARE(root->activeAction(), entry);

        // Send the moves to the root as Qt does when forwarding through the
        // popup grab. Keep the close inside this dispatch, before any timer.
        const auto move = [root](QPoint pos) {
            QMouseEvent event(QEvent::MouseMove, pos, root->mapToGlobal(pos), Qt::NoButton,
                              Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(root, &event);
        };
        QAction *expected = nullptr;
        if (directional) {
            const auto from = root->actionGeometry(entry);
            const auto to = root->actionGeometry(root->actions().at(2 + offset)); // Take Screenshot
            move({from.right() - 5, from.center().y()});
            QVERIFY(submenu->isVisible());
            // Move down and sharply away from the submenu on the right.
            move({to.left() + 5, to.center().y()});
            expected = entry; // Discarding the sloppy state skips action selection.
        } else {
            // QMenu resets sloppy tracking on Show while preserving an
            // already-open child. A separator then clears the active action.
            QShowEvent show;
            QApplication::sendEvent(root, &show);
            QVERIFY(submenu->isVisible());
            auto *separator = root->actions().at(1 + offset);
            QVERIFY(separator->isSeparator());
            const auto pos = root->actionGeometry(separator).center();
            QCOMPARE(root->actionAt(pos), separator);
            move(pos);
        }
        QVERIFY(!submenu->isVisible());
        QVERIFY(root->isVisible());
        QCOMPARE(root->activeAction(), expected);
        QCOMPARE(window.m_overlay->isVisible(), railState == 2);
    }

    void settingsMenuPlatformDismissal_data()
    {
        QTest::addColumn<QString>("target");
        QTest::newRow("root-only") << u"root-only"_s;
        QTest::newRow("root-with-submenu") << u"root-with-submenu"_s;
        QTest::newRow("submenu") << u"submenu"_s;
    }

    void settingsMenuPlatformDismissal()
    {
        QFETCH(QString, target);
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *list = window.findChild<QListWidget *>();
        toggle->click();
        QTRY_VERIFY(list->hasFocus());
        QTest::keyClick(list, Qt::Key_F10);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        QVERIFY(window.m_overlay->isVisible());

        auto *menu = window.m_settingsMenu;
        menu->setActiveAction(window.m_toggleShareMetric);
        QTest::keyClick(menu, Qt::Key_Return);
        QTRY_VERIFY(!menu->isVisible());
        QVERIFY(window.m_overlay->isVisible());
        QTRY_VERIFY(list->hasFocus());
        QCOMPARE(window.m_toggleShareMetric->text(), u"Show Share of RAM"_s);

        if (target != u"root-only"_s) {
            window.selectPage(Window::Page::Cpu);
            toggle->click();
            QTRY_VERIFY(list->hasFocus());
        }
        QTest::keyClick(list, Qt::Key_F10);
        QTRY_VERIFY(menu->isVisible());
        auto *entry = menu->actions().first();
        auto *submenu = entry->menu();
        if (target != u"root-only"_s) {
            menu->setActiveAction(entry);
            QTest::keyClick(menu, Qt::Key_Right);
            QTRY_VERIFY(submenu->isVisible());
            QVERIFY(window.m_overlay->isVisible());
        }
        auto *platformWindow = target == u"submenu"_s ? submenu->windowHandle() : menu->windowHandle();
        QVERIFY(platformWindow);
        // A compositor can dismiss a grabbed popup without forwarding the
        // outside click to the overlay. Qt delivers a close to the popup window.
        QCloseEvent close;
        QSpontaneKeyEvent::setSpontaneous(&close);
        QApplication::instance()->notify(platformWindow, &close);
        QVERIFY(close.isAccepted());
        QTRY_VERIFY(!menu->isVisible());
        QVERIFY(!window.m_overlay->isVisible());
    }

    void settingsMenuTeardown_data()
    {
        QTest::addColumn<bool>("withSubmenu");
        QTest::newRow("root") << false;
        QTest::newRow("submenu") << true;
    }

    void settingsMenuTeardown()
    {
        QFETCH(bool, withSubmenu);
        // #57: closing or destroying the window with both layers visible
        // must disconnect the overlay's focus callback before teardown.
        Fixture fixture;
        for (bool closeFirst : {true, false}) {
            About::AboutWindow window(fixture.paths);
            window.show();
            window.activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(&window));
            auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
            auto *list = window.findChild<QListWidget *>();
            if (withSubmenu)
                window.selectPage(Window::Page::Cpu);
            toggle->click();
            QTRY_VERIFY(list->hasFocus());
            QVERIFY(window.m_overlay->isAncestorOf(list));
            QTest::keyClick(list, Qt::Key_F10);
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
            QVERIFY(window.m_overlay->isAncestorOf(list));
            auto *root = window.m_settingsMenu;
            auto *entry = root->actions().first();
            auto *submenu = entry->menu();
            if (withSubmenu) {
                root->setActiveAction(entry);
                QTest::keyClick(root, Qt::Key_Right);
                QTRY_VERIFY(submenu->isVisible());
            }
            if (closeFirst) {
                window.close();
                QTRY_VERIFY(!window.isVisible());
                QVERIFY(!root->isVisible());
                QVERIFY(!submenu->isVisible());
            }
        }
    }

    void translatedSettingsWidth()
    {
        class SettingsTranslator : public QTranslator {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *source, const char *, int) const override
            {
                return QByteArrayView(source) == "Settings" ? u"Settings for Platinum Task Manager"_s : QString();
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        window.setFont(QFont(window.font().family(), 24));
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *list = window.findChild<QListWidget *>();
        auto *panel = gear->parentWidget();
        auto *dock = panel->parentWidget();
        QCOMPARE(gear->toolTip(), u"Settings for Platinum Task Manager"_s);
        QCOMPARE(gear->accessibleName(), gear->toolTip());
        toggle->click();
        QTRY_VERIFY(panel->parentWidget() != dock);
        const int expandedWidth = gear->sizeHint().width();
        QVERIFY(expandedWidth > list->sizeHintForColumn(0));
        QCOMPARE(panel->width(), expandedWidth + 1);
        const int threshold = window.minimumWidth() + panel->width() - 1 - dock->width() + 8;
        window.resize(threshold - 1, window.height());
        QTRY_VERIFY(panel->parentWidget() != dock);
        window.resize(threshold, window.height());
        QTRY_COMPARE(panel->parentWidget(), dock);
        QTRY_COMPARE(gear->width(), expandedWidth);
        window.resize(threshold - 1, window.height());
        QTRY_COMPARE(gear->toolButtonStyle(), Qt::ToolButtonIconOnly);
    }

    void columnsFollowScrollbar()
    {
        // fitColumns(true) blocks the header's signals on viewport resizes.
        // The columns must still fill the viewport exactly when the vertical
        // scroll bar appears or disappears without the window width changing.
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 8000000 kB\nMemAvailable: 4000000 kB\n");
        for (int i = 0; i < 40; ++i) {
            fixture.app(u"app%1"_s.arg(i), 200 + i, "App " + QByteArray::number(i));
            fixture.pss(200 + i, 1000 + i);
        }
        About::AboutWindow window(fixture.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view = window.findChild<QTreeView *>();
        auto *header = view->header();
        const auto filled = [&] {
            return header->sectionSize(0) + header->sectionSize(1) + header->sectionSize(2) + header->sectionSize(3)
                == view->viewport()->width()
                && header->length() == view->viewport()->width();
        };
        QTRY_VERIFY(view->model()->rowCount() >= 40);
        QTRY_VERIFY(view->verticalScrollBar()->isVisible());
        QTRY_VERIFY(filled());
        const int width = window.width();

        window.resize(width, 2000);
        QTRY_VERIFY(!view->verticalScrollBar()->isVisible());
        QTRY_VERIFY(filled());
        window.resize(width, 330);
        QTRY_VERIFY(view->verticalScrollBar()->isVisible());
        QTRY_VERIFY(filled());
        QCOMPARE(window.width(), width);
    }

    void screenshotSaves()
    {
        Fixture fixture;
        const auto originalConfig = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([originalConfig] {
            if (originalConfig.isNull()) {
                qunsetenv("XDG_CONFIG_HOME");
            } else {
                qputenv("XDG_CONFIG_HOME", originalConfig);
            }
        });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        const auto pictures = fixture.dir.filePath(u"Custom Pictures"_s);
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(pictures) + "\"\n");
        About::AboutWindow window(fixture.paths);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        window.m_timer->stop();
        QTRY_VERIFY(!window.m_watcher.isRunning());
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        auto *list = window.findChild<QListWidget *>();
        auto *panel = list->parentWidget();
        auto *dock = panel->parentWidget();
        const QDir directory(pictures);
        QAction *capture = nullptr;
        for (bool overlay : {false, true}) {
            const auto previous = directory.entryList({u"*.png"_s}, QDir::Files);
            QImage clean;
            QRect covered;
            if (overlay) {
                window.activateWindow();
                QVERIFY(QTest::qWaitForWindowActive(&window));
                clean = window.grab().toImage();
                toggle->click();
                QTRY_VERIFY(list->hasFocus());
                QVERIFY(panel->parentWidget() != dock);
                const int left = panel->x() + dock->width();
                covered = QRect(left, panel->y() + toggle->height(), panel->geometry().right() - left,
                                list->height() / 2);
                QVERIFY(!covered.isEmpty());
                QVERIFY(window.grab().toImage().copy(covered) != clean.copy(covered));
                QTest::keyClick(list, Qt::Key_F10);
            } else {
                QTest::mouseClick(gear, Qt::LeftButton);
            }
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
            auto *menu = window.m_settingsMenu;
            capture = menu->actions()[2];
            QCOMPARE(capture->text(), u"Take Screenshot"_s);
            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(capture).center());
            QTRY_VERIFY(!menu->isVisible());
            QTRY_COMPARE(panel->parentWidget(), dock);
            QTRY_COMPARE(directory.entryList({u"*.png"_s}, QDir::Files).size(), previous.size() + 1);
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            auto *message = window.findChild<QMessageBox *>();
            QCOMPARE(message->icon(), QMessageBox::Information);
            if (overlay) {
                for (const auto &name : directory.entryList({u"*.png"_s}, QDir::Files)) {
                    if (!previous.contains(name)) {
                        const QImage saved(directory.filePath(name));
                        const qreal scale = window.devicePixelRatioF();
                        const QRect pixels(covered.topLeft() * scale, covered.size() * scale);
                        QCOMPARE(saved.copy(pixels).convertToFormat(clean.format()), clean.copy(pixels));
                    }
                }
            }
            message->accept();
            QTRY_VERIFY(!window.findChild<QMessageBox *>());
        }
        fixture.write(u"normal-file"_s, "");
        const auto permissions = QFileInfo(fixture.dir.filePath(u"normal-file"_s)).permissions();
        for (const auto &name : directory.entryList({u"*.png"_s}, QDir::Files)) {
            QCOMPARE(QFileInfo(directory.filePath(name)).permissions(), permissions);
            const QImage image(directory.filePath(name), "PNG");
            QVERIFY(!image.isNull());
            QCOMPARE(image.size(), window.size() * window.devicePixelRatioF());
            bool hasContent = false;
            for (int y = 0; y < image.height() && !hasContent; ++y) {
                for (int x = 0; x < image.width() && !hasContent; ++x) {
                    hasContent = image.pixel(x, y) != image.pixel(0, 0);
                }
            }
            QVERIFY(hasContent);
        }
        // Force a partial write after Qt has opened the PNG successfully.
        {
            struct rlimit previous {};
            QVERIFY(getrlimit(RLIMIT_FSIZE, &previous) == 0);
            const auto previousHandler = std::signal(SIGXFSZ, SIG_IGN);
            QVERIFY(previousHandler != SIG_ERR);
            const auto restoreLimit = qScopeGuard([&] {
                setrlimit(RLIMIT_FSIZE, &previous);
                std::signal(SIGXFSZ, previousHandler);
            });
            const struct rlimit smallLimit{1000, previous.rlim_max};
            QVERIFY(setrlimit(RLIMIT_FSIZE, &smallLimit) == 0);
            capture->trigger();
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            auto *warning = window.findChild<QMessageBox *>();
            QCOMPARE(warning->icon(), QMessageBox::Warning);
            QCOMPARE(directory.entryList({u"*.png"_s}, QDir::Files).size(), 2);
            warning->accept();
            QTRY_VERIFY(!window.findChild<QMessageBox *>());
        }
        fixture.write(u"Blocked Pictures"_s, "regular file");
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\""
            + QFile::encodeName(fixture.dir.filePath(u"Blocked Pictures"_s)) + "\"\n");
        capture->trigger();
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *message = window.findChild<QMessageBox *>();
        QCOMPARE(message->icon(), QMessageBox::Warning);
        QVERIFY(message->text().contains(u"Blocked Pictures"_s));
    }

    void decoratedScreenshot_data()
    {
        QTest::addColumn<QString>("scenario");
        for (const auto *row : {"success", "padded", "non-kde", "desktop-unset", "offscreen-default",
            "no-service", "NoAuthorized", "NoActiveWindow", "Cancelled", "FileDescriptor", "InvalidWindow",
            "AccessDenied", "ServiceUnknown", "capture-timeout", "identity-timeout", "stalled-pipe",
            "bad-type", "wrong-dbus-type", "zero-width", "short-height", "oversized", "byte-cap",
            "bad-stride", "bad-scale", "infinite-scale", "mismatched-scale", "bad-format", "short-read",
            "long-read", "other-pid", "transient", "missing-transient", "non-normal", "wrong-desktop",
            "wrong-caption", "empty-identity", "partial-identity", "bad-window-id", "reentry", "destroy", "destroy-capture",
            "destroy-identity", "inactive", "overlay"}) {
            QTest::newRow(row) << QString::fromLatin1(row);
        }
    }

    void decoratedScreenshot()
    {
        QFETCH(QString, scenario);
        auto &fake = *m_fakeScreenshot;
        Fixture fixture;
        const auto oldConfig = qgetenv("XDG_CONFIG_HOME");
        const auto oldDesktop = qgetenv("XDG_CURRENT_DESKTOP");
        const auto restore = qScopeGuard([&] {
            qputenv("XDG_CONFIG_HOME", oldConfig);
            if (oldDesktop.isNull())
                qunsetenv("XDG_CURRENT_DESKTOP");
            else
                qputenv("XDG_CURRENT_DESKTOP", oldDesktop);
            fake.reset();
        });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        if (scenario == u"desktop-unset")
            qunsetenv("XDG_CURRENT_DESKTOP");
        else
            qputenv("XDG_CURRENT_DESKTOP", scenario == u"non-kde" ? "GNOME" : "X-CUSTOM:KDE");
        const auto pictures = fixture.dir.filePath(u"Pictures"_s);
        const QDir directory(pictures);
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(pictures) + "\"\n");

        auto source = *m_screenshotSource;
        auto window = std::make_unique<Window>(fixture.paths);
        if (scenario != u"offscreen-default")
            window->m_screenshotSource = &source;
        window->show();
        window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        QTRY_VERIFY(window->m_machine && !window->m_refreshActive);
        window->m_timer->stop();
        window->m_timer->disconnect(window.get());
        if (scenario == u"success" || scenario == u"offscreen-default") {
            QTest::qWait(150);
            QCOMPARE(fake.captureCalls, 0);
            QCOMPARE(fake.infoCalls, 0);
        }
        window->openSettingsMenu();
        auto *capture = window->m_screenshotAction;
        QVERIFY(capture->isVisible());

        fake.prepare(window->size(), window->devicePixelRatioF(), window->windowTitle(), source, scenario == u"padded");
        using Stream = ScreenshotFixture::FakeKWin::Stream;
        bool identityRejected = true;
        if (scenario == u"other-pid")
            fake.identity[u"pid"_s] = source.pid + 1;
        else if (scenario == u"transient")
            fake.identity[u"hasTransientParent"_s] = true;
        else if (scenario == u"missing-transient")
            fake.identity.remove(u"hasTransientParent"_s);
        else if (scenario == u"non-normal")
            fake.identity[u"type"_s] = 6;
        else if (scenario == u"wrong-desktop")
            fake.identity[u"desktopFile"_s] = u"org.example.Other"_s;
        else if (scenario == u"wrong-caption")
            fake.identity[u"caption"_s] = u"Another window"_s;
        else if (scenario == u"empty-identity")
            fake.identity.clear();
        else if (scenario == u"partial-identity")
            fake.identity.remove(u"pid"_s);
        else if (scenario == u"identity-timeout")
            fake.stream = Stream::IdentityTimeout;
        else
            identityRejected = false;

        bool badMetadata = true;
        if (scenario == u"bad-type")
            fake.metadata[u"type"_s] = u"png"_s;
        else if (scenario == u"wrong-dbus-type")
            fake.metadata[u"width"_s] = fake.metadata.value(u"width"_s).toString();
        else if (scenario == u"zero-width")
            fake.metadata[u"width"_s] = 0u;
        else if (scenario == u"short-height")
            fake.metadata[u"height"_s] = 12u;
        else if (scenario == u"oversized")
            fake.metadata[u"height"_s] = std::numeric_limits<uint>::max();
        else if (scenario == u"byte-cap")
            fake.metadata[u"stride"_s] = std::numeric_limits<uint>::max();
        else if (scenario == u"bad-stride")
            fake.metadata[u"stride"_s] = 8u;
        else if (scenario == u"bad-scale")
            fake.metadata[u"scale"_s] = 0.0;
        else if (scenario == u"infinite-scale")
            fake.metadata[u"scale"_s] = std::numeric_limits<double>::infinity();
        else if (scenario == u"mismatched-scale")
            fake.metadata[u"scale"_s] = 0.5;
        else if (scenario == u"bad-format")
            fake.metadata[u"format"_s] = uint(QImage::Format_Indexed8);
        else if (scenario == u"bad-window-id")
            fake.metadata[u"windowId"_s] = QString();
        else
            badMetadata = false;

        if (scenario == u"no-service")
            source.captureService = u"org.kde.KWin.NonexistentTestService"_s;
        if (scenario == u"AccessDenied" || scenario == u"ServiceUnknown")
            fake.error = u"org.freedesktop.DBus.Error."_s + scenario;
        else if (!scenario.isEmpty() && scenario.front().isUpper())
            fake.error = u"org.kde.KWin.ScreenShot2.Error."_s + scenario;
        if (scenario == u"capture-timeout")
            fake.stream = Stream::CaptureTimeout;
        if (scenario == u"stalled-pipe" || scenario == u"destroy")
            fake.stream = Stream::Stall;
        if (scenario == u"destroy")
            source.readTimeoutMs = 6000;
        if (scenario == u"destroy-capture") {
            fake.stream = Stream::CaptureTimeout;
            source.captureTimeoutMs = 6000;
        }
        if (scenario == u"destroy-identity") {
            fake.stream = Stream::IdentityTimeout;
            source.identityTimeoutMs = 6000;
        }
        if (scenario == u"short-read")
            fake.stream = Stream::Short;
        if (scenario == u"long-read")
            fake.stream = Stream::Long;

        // Simulate the normal menu popup dismissal before an action is emitted.
        window->m_settingsMenu->hide();
        window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        if (scenario == u"overlay") {
            auto *list = window->findChild<QListWidget *>();
            auto *dock = list->parentWidget()->parentWidget();
            auto *toggle = window->findChild<QToolButton *>(u"navigationToggle"_s);
            window->resize(window->minimumSizeHint().width(), window->height());
            QTRY_VERIFY(window->width() < window->m_foldThreshold);
            toggle->click();
            QTRY_VERIFY(!window->m_overlay->isHidden());
            QTest::keyClick(list, Qt::Key_F10);
            QVERIFY(window->m_settingsMenu->isVisible());
            fake.prepare(window->size(), window->devicePixelRatioF(), window->windowTitle(), source);
            fake.onCapture = [&window, list, dock] {
                QVERIFY(window->m_overlay->isHidden());
                QVERIFY(!window->m_settingsMenu->isVisible());
                QCOMPARE(list->parentWidget()->parentWidget(), dock);
            };
        }
        QWidget other;
        if (scenario == u"inactive") {
            other.show();
            other.activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(&other));
        }

        const auto pipeDescriptors = [](ino_t inode) {
            const auto target = u"pipe:[%1]"_s.arg(inode);
            const QDir fds(u"/proc/self/fd"_s);
            return std::ranges::count_if(fds.entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot),
                [&](const QString &entry) {
                    std::array<char, 128> link;
                    const auto path = QFile::encodeName(fds.filePath(entry));
                    const auto n = ::readlink(path.constData(), link.data(), link.size());
                    return n > 0 && QByteArrayView(link.data(), n) == target.toLatin1();
                });
        };
        const auto pushTrace = qScopeGuard([] { screenshotReadTrace = nullptr; });
        screenshotReadTrace = &fake.trace;
        capture->trigger();
        if (scenario == u"overlay") {
            QVERIFY(window->m_overlay->isHidden());
            QVERIFY(!window->m_settingsMenu->isVisible());
            window->activateWindow();
        }
        const auto fallback = window->grab().toImage();
        if (scenario == u"reentry") {
            capture->trigger();
            QTRY_COMPARE_WITH_TIMEOUT(fake.captureCalls, 1, 1000);
            capture->trigger();
        }
        if (scenario.startsWith(u"destroy")) {
            QTRY_VERIFY_WITH_TIMEOUT(fake.sent > 0, 1000);
            if (scenario == u"destroy")
                QTRY_VERIFY_WITH_TIMEOUT(fake.trace.bytes.load() > 0, 1000);
            if (scenario == u"destroy-identity")
                QTRY_COMPARE_WITH_TIMEOUT(fake.infoCalls, 1, 1000);
            window.reset();
            QTRY_VERIFY_WITH_TIMEOUT(fake.readerClosed(), 500);
            QVERIFY(directory.entryList(QDir::Files).isEmpty());
            const auto pipe = fake.trace.pipe.load();
            QVERIFY(pipe != 0);
            fake.reset();
            QTRY_COMPARE_WITH_TIMEOUT(pipeDescriptors(pipe), 0, 500);
            return;
        }

        QEventLoop untilSaved;
        QTimer checkSaved;
        connect(&checkSaved, &QTimer::timeout, &untilSaved, [&] {
            if (window->findChild<QMessageBox *>())
                untilSaved.quit();
        });
        checkSaved.start(5);
        QTimer::singleShot(1600, &untilSaved, &QEventLoop::quit);
        untilSaved.exec();
        auto *message = window->findChild<QMessageBox *>();
        QVERIFY(message);
        QCOMPARE(message->icon(), QMessageBox::Information);
        const auto files = directory.entryList({u"*.png"_s}, QDir::Files);
        QCOMPARE(files.size(), 1);
        QVERIFY(message->text().contains(directory.filePath(files.front())));
        const QImage saved(directory.filePath(files.front()), "PNG");
        QVERIFY(!saved.isNull());

        const bool decorated = scenario == u"success" || scenario == u"padded" || scenario == u"reentry" || scenario == u"overlay";
        const auto pixels = [](const QImage &image) {
            return image.convertToFormat(QImage::Format_RGBA8888);
        };
        if (identityRejected || badMetadata || scenario == u"capture-timeout") {
            QVERIFY(fake.sent > 0);
            QVERIFY(fake.readerClosed());
            QCOMPARE(fake.trace.bytes.load(), 0);
        }
        if (scenario == u"short-read" || scenario == u"long-read") {
            QCOMPARE(fake.sent, fake.payload.size());
            QCOMPARE(fake.trace.bytes.load(), fake.payload.size());
        }
        if (scenario == u"stalled-pipe")
            QCOMPARE(fake.trace.bytes.load(), 16);
        if (decorated) {
            QCOMPARE(saved.size(), fake.expected.size());
            QCOMPARE(pixels(saved), pixels(fake.expected));
            QCOMPARE(fake.trace.bytes.load(), fake.payload.size());
            QCOMPARE(fake.windowId, fake.id);
            QCOMPARE(fake.options, (QVariantMap{{u"include-decoration"_s, true}, {u"include-shadow"_s, true},
                {u"include-cursor"_s, false}, {u"native-resolution"_s, true}}));
        } else {
            QCOMPARE(saved.size(), fallback.size());
            QCOMPARE(pixels(saved), pixels(fallback));
        }

        const bool noCapture = scenario == u"no-service" || scenario == u"non-kde" || scenario == u"desktop-unset"
            || scenario == u"offscreen-default" || scenario == u"inactive";
        QCOMPARE(fake.captureCalls, noCapture ? 0 : 1);
        const bool sawIdentity = !noCapture && !badMetadata && fake.error.isEmpty() && scenario != u"capture-timeout";
        QCOMPARE(fake.infoCalls, sawIdentity ? 1 : 0);
        message->accept();
        const auto pipe = fake.trace.pipe.load();
        fake.reset();
        if (pipe)
            QTRY_COMPARE_WITH_TIMEOUT(pipeDescriptors(pipe), 0, 500);
    }

    void screenshotEveryPage()
    {
        Fixture fixture;
        const auto previous = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", previous); });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        const auto pictures = fixture.dir.filePath(u"Pictures"_s);
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(pictures) + "\"\n");
        Window window(fixture.paths);
        window.show();
        for (const auto page : {Window::Page::Applications, Window::Page::Processes, Window::Page::Cpu,
                                Window::Page::Memory, Window::Page::Network}) {
            window.selectPage(page);
            window.activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(&window));
            window.openSettingsMenu();
            QVERIFY(window.m_screenshotAction->isVisible());
            window.m_screenshotAction->trigger();
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            auto *message = window.findChild<QMessageBox *>();
            QCOMPARE(message->icon(), QMessageBox::Information);
            message->accept();
            QTRY_VERIFY(!window.findChild<QMessageBox *>());
        }
        QCOMPARE(QDir(pictures).entryList({u"*.png"_s}, QDir::Files).size(), 5);
    }

    void endTaskVerifiedRows_data()
    {
        QTest::addColumn<QByteArray>("firstScope");
        QTest::addColumn<QByteArray>("secondScope");
        QTest::newRow("scope") << QByteArray("/app-editor.scope") << QByteArray("/app-editor.scope");
        QTest::newRow("executable") << QByteArray() << QByteArray();
        QTest::newRow("steam-service") << QByteArray("/app-steam@123.service") << QByteArray("/app-steam@123.service");
        QTest::newRow("antigravity-split") << QByteArray("/app-antigravity-123.scope")
                                          << QByteArray("/app-antigravity@456.service");
    }

    void endTaskVerifiedRows()
    {
        QFETCH(QByteArray, firstScope);
        QFETCH(QByteArray, secondScope);
        EndTaskFixture f;
        About::AppMemory app;
        app.id = u"example"_s;
        app.pids = {u"101"_s, u"102"_s};
        f.process(101, firstScope, "DISPLAY=:3", u"/usr/bin/sleep"_s);
        f.process(102, secondScope, "DISPLAY=:3", u"/usr/bin/true"_s);
        if (firstScope.isEmpty()) {
            app.controlExecutables = {{u"101"_s, u"/usr/bin/sleep"_s}, {u"102"_s, u"/usr/bin/true"_s}};
        } else {
            app.scopes = {{u"101"_s, QString::fromLatin1(firstScope)}, {u"102"_s, QString::fromLatin1(secondScope)}};
        }
        // Extra entries in either index must never expand the row's PID list.
        f.process(103, firstScope, "DISPLAY=:3");
        app.scopes.insert(u"103"_s, QString::fromLatin1(firstScope));
        app.controlExecutables.insert(u"103"_s, u"/usr/bin/sleep"_s);

        const auto prepared = About::prepareEndTask(app, {{}, ":3"}, f.source);
        QCOMPARE(About::endTargetCount(*prepared), 2);
        QCOMPARE(About::endTargetSkips(*prepared).total(), 0);
        QCOMPARE(f.sessionReads, 0);
        QCOMPARE(About::endTask(*prepared).ended, 2);
        std::ranges::sort(f.sent);
        QCOMPARE(f.sent, (QList<std::pair<int, int>>{{101, SIGKILL}, {102, SIGKILL}}));
    }

    void endTaskSessions_data()
    {
        QTest::addColumn<QByteArray>("wayland");
        QTest::addColumn<QByteArray>("x11");
        QTest::addColumn<QByteArray>("environment");
        QTest::addColumn<int>("sessions");
        QTest::addColumn<bool>("allow");
        QTest::addColumn<int>("reads");

        const QByteArray socket = "/run/example/wayland-0";
        const QByteArray display = ":3";
        const QByteArray absent;
        const auto env = [](const QByteArray &wayland, const QByteArray &x11) {
            return "XDG_RUNTIME_DIR=/run/example" + QByteArray(1, '\0')
                + (wayland.isNull() ? QByteArray() : "WAYLAND_DISPLAY=" + wayland + '\0')
                + (x11.isNull() ? QByteArray() : "DISPLAY=" + x11 + '\0');
        };
        QTest::newRow("both-match") << socket << display << env("wayland-0", display) << 2 << true << 0;
        QTest::newRow("absolute-wayland") << socket << absent << env(socket, absent) << 2 << true << 0;
        QTest::newRow("wayland-mismatch") << socket << display << env("wayland-9", display) << 1 << false << 0;
        QTest::newRow("x11-mismatch") << socket << display << env("wayland-0", ":9") << 1 << false << 0;
        QTest::newRow("conflicting-duplicate") << socket << display
            << (env("wayland-0", ":9") + "DISPLAY=:3") << 1 << false << 0;
        QTest::newRow("x11-on-wayland-only") << socket << absent << env(absent, display) << 1 << false << 0;
        QTest::newRow("wayland-on-x11-only") << absent << display << env("wayland-0", absent) << 1 << false << 0;
        QTest::newRow("one-session") << socket << display << QByteArray(40, '\0') << 1 << true << 1;
        QTest::newRow("two-sessions") << socket << display << QByteArray() << 2 << false << 1;
        QTest::newRow("unknown-sessions") << socket << display << QByteArray() << -1 << false << 1;
        QTest::newRow("no-graphical-session") << absent << absent << QByteArray() << 0 << false << 1;
    }

    void endTaskSessions()
    {
        QFETCH(QByteArray, wayland);
        QFETCH(QByteArray, x11);
        QFETCH(QByteArray, environment);
        QFETCH(int, sessions);
        QFETCH(bool, allow);
        QFETCH(int, reads);
        EndTaskFixture f;
        f.sessions = sessions;
        f.process(101, "/app-example.scope", environment);
        f.process(102, {}, environment);
        About::AppMemory app;
        app.id = u"example"_s;
        app.pids = {u"101"_s, u"102"_s};
        app.scopes.insert(u"101"_s, u"/app-example.scope"_s);
        app.controlExecutables.insert(u"102"_s, u"/usr/bin/sleep"_s);

        const auto prepared = About::prepareEndTask(app, {wayland, x11}, f.source);
        QCOMPARE(About::endTargetCount(*prepared), allow ? 2 : 0);
        QCOMPARE(About::endTargetSkips(*prepared).session, allow ? 0 : 2);
        const auto result = About::endTask(*prepared);
        QCOMPARE(result.ended, allow ? 2 : 0);
        QCOMPARE(result.skipped.session, allow ? 0 : 2);
        QCOMPARE(f.sessionReads.load(), reads);
    }

    void endTaskLogindState()
    {
        constexpr uint uid = 1000;
        const QByteArrayList both{"one", "two"};
        std::optional<QByteArrayList> first, second;
        QHash<QByteArray, About::LoginSession> records;
        int reads = 0;
        About::LoginSessions sessions{
            [&](uint user) -> std::optional<QByteArrayList> {
                if (user != uid)
                    return {};
                return ++reads == 1 ? first : second;
            },
            [&](QByteArrayView id) -> std::optional<About::LoginSession> {
                const auto it = records.constFind(id.toByteArray());
                if (it == records.cend())
                    return {};
                return it.value();
            }
        };
        const auto count = [&] {
            reads = 0;
            return About::graphicalSessionCount(sessions, uid);
        };

        QCOMPARE(count(), -1); // First list failed.
        QCOMPARE(reads, 1);
        first = second = QByteArrayList{};
        QCOMPARE(count(), 0);
        QCOMPARE(reads, 2);
        second = both;
        QCOMPARE(count(), -1); // A session appeared after an empty list.
        first = both;
        records.insert("one", {uid, "wayland"});
        QCOMPARE(count(), -1); // Missing session or unreadable owner or type.
        records.insert("two", {uid, "tty"});
        QCOMPARE(count(), 1);
        QCOMPARE(reads, 2);
        records["two"].type = "unspecified";
        QCOMPARE(count(), 1);
        records["two"].type = "web";
        QCOMPARE(count(), 1);
        records["two"].type = "x11";
        QCOMPARE(count(), 2);
        records["two"].uid = uid + 1;
        QCOMPARE(count(), -1);
        records.insert("two", {uid, {}});
        QCOMPARE(count(), -1);
        records["two"].type = "unknown";
        QCOMPARE(count(), -1);
        first = second = QByteArrayList{"../one"};
        QCOMPARE(count(), -1);

        first = both;
        records["two"].type = "tty";
        second.reset();
        QCOMPARE(count(), -1); // Second list failed.
        second = QByteArrayList{"one"};
        QCOMPARE(count(), -1); // The count would still be one, but the list changed.
        second = first;
        QCOMPARE(About::graphicalSessionCount({{}, sessions.session}, uid), -1);
        QCOMPARE(About::graphicalSessionCount({sessions.ids, {}}, uid), -1);
    }

    void systemLoginSessions()
    {
        const auto sessions = About::systemLoginSessions();
        QVERIFY(!sessions.session("../2"));
        QVERIFY(!sessions.session({}));
        QVERIFY(!sessions.session("ptmNoSuchSession999999"));
        QVERIFY(!sessions.ids(0xFFFF));
        QVERIFY(!sessions.ids(std::numeric_limits<uint>::max()));

        uint unused = 100000;
        while (QFileInfo::exists(u"/run/systemd/users/%1"_s.arg(unused)))
            ++unused;
        const auto ids = sessions.ids(unused);
        QVERIFY(ids);
        QVERIFY(ids->isEmpty());

        const auto uid = getuid();
        const auto ownIds = sessions.ids(uid);
        QVERIFY(ownIds);
        // A build container may have no login sessions.
        for (const auto &id : *ownIds) {
            const auto session = sessions.session(id);
            QVERIFY(session);
            QCOMPARE(session->uid, uid);
            QVERIFY(!session->type.isEmpty());
            QVERIFY(!sessions.session(id + QByteArray("\0x", 2)));
        }
    }

    void endTaskRejectsStaleRow()
    {
        const auto scope = u"/app-example.scope"_s;
        EndTaskFixture f;
        f.process(101, scope.toLatin1() + "/child", "DISPLAY=:3");
        f.process(102, scope.toLatin1() + "-other", "DISPLAY=:3");
        f.write(u"proc/103/cgroup"_s, "0::" + scope.toLatin1() + '\n'); // No userspace executable.
        About::AppMemory app;
        app.id = u"example"_s;
        app.pids = {u"1"_s, u"101"_s, u"102"_s, u"103"_s};
        for (const auto &pid : app.pids)
            app.scopes.insert(pid, scope);
        const About::GraphicalDisplays displays{{}, ":3"};
        const auto verified = About::prepareEndTask(app, displays, f.source);
        QCOMPARE(About::endTargetCount(*verified), 1);
        QCOMPARE(About::endTargetSkips(*verified).identity, 3);

        ++f.source.uid;
        const auto wrongOwner = About::prepareEndTask(app, displays, f.source);
        QCOMPARE(About::endTargetCount(*wrongOwner), 0);
        QCOMPARE(About::endTargetSkips(*wrongOwner).identity, 4);
        --f.source.uid;

        const auto reattributed = [](const QString &, const auto &) { return QSet<QString>{}; };
        f.source.attributedPids = reattributed;
        const auto movedWithinUnit = About::prepareEndTask(app, displays, f.source);
        QCOMPARE(About::endTargetCount(*movedWithinUnit), 0);
        QCOMPARE(About::endTargetSkips(*movedWithinUnit).identity, 4);
        QVERIFY(f.sent.isEmpty());
    }

    void endTaskRechecksIdentity_data()
    {
        QTest::addColumn<QByteArray>("cgroup");
        QTest::addColumn<QByteArray>("environment");
        QTest::addColumn<QString>("exe");
        QTest::addColumn<bool>("reattributed");
        QTest::addColumn<bool>("sessionFailure");
        QTest::newRow("moved-unit") << QByteArray("/app-other.scope") << QByteArray("DISPLAY=:3")
            << u"/usr/bin/sleep"_s << false << false;
        QTest::newRow("executable-swap") << QByteArray("/app-example.scope") << QByteArray("DISPLAY=:3")
            << u"/usr/bin/true"_s << false << false;
        QTest::newRow("display-swap") << QByteArray("/app-example.scope") << QByteArray("DISPLAY=:4")
            << u"/usr/bin/sleep"_s << false << true;
        QTest::newRow("moved-within-unit") << QByteArray("/app-example.scope") << QByteArray("DISPLAY=:3")
            << u"/usr/bin/sleep"_s << true << false;
    }

    void endTaskRechecksIdentity()
    {
        QFETCH(QByteArray, cgroup);
        QFETCH(QByteArray, environment);
        QFETCH(QString, exe);
        QFETCH(bool, reattributed);
        QFETCH(bool, sessionFailure);
        EndTaskFixture f;
        f.process(101, "/app-example.scope", "DISPLAY=:3");
        QSet<QString> current{u"101"_s};
        f.source.attributedPids = [&](const QString &, const auto &) { return current; };
        About::AppMemory app;
        app.id = u"example"_s;
        app.pids = current;
        app.scopes.insert(u"101"_s, u"/app-example.scope"_s);
        const auto prepared = About::prepareEndTask(app, {{}, ":3"}, f.source);
        QCOMPARE(About::endTargetCount(*prepared), 1);
        f.process(101, cgroup, environment, exe);
        if (reattributed)
            current.clear();
        const auto result = About::endTask(*prepared);
        QCOMPARE(result.ended, 0);
        QCOMPARE(result.failed, 0);
        QCOMPARE(result.skipped.identity, sessionFailure ? 0 : 1);
        QCOMPARE(result.skipped.session, sessionFailure ? 1 : 0);
        QVERIFY(f.sent.isEmpty());
        QCOMPARE(f.sessionReads, 0);
    }

    void endTaskOwnRow_data()
    {
        QTest::addColumn<QString>("rowId");
        QTest::addColumn<bool>("targetSelf");
        QTest::newRow("own") << QString(About::TaskManagerId) << true;
        QTest::newRow("foreign") << u"some-other-app"_s << false;
    }

    void endTaskOwnRow()
    {
        QFETCH(QString, rowId);
        QFETCH(bool, targetSelf);
        const int self = getpid();
        const int other = self + 1;
        EndTaskFixture f;
        f.process(self, "/app-task-manager.scope", "DISPLAY=:3");
        f.process(other, "/app-task-manager.scope", "DISPLAY=:3");
        About::AppMemory app;
        app.id = rowId;
        app.pids = {QString::number(self), QString::number(other)};
        for (const auto &pid : app.pids)
            app.scopes.insert(pid, u"/app-task-manager.scope"_s);
        const auto prepared = About::prepareEndTask(app, {{}, ":3"}, f.source);
        QCOMPARE(About::endTargetCount(*prepared), targetSelf ? 2 : 1);
        QCOMPARE(About::endTargetSkips(*prepared).identity, targetSelf ? 0 : 1);
        QCOMPARE(About::endTask(*prepared).ended, targetSelf ? 2 : 1);
        QList<std::pair<int, int>> expected{{other, SIGKILL}};
        if (targetSelf)
            expected.append({self, SIGKILL});
        QCOMPARE(f.sent, expected);
    }

    void endTaskWindowlessDelete()
    {
        EndTaskFixture f;
        const int self = getpid();
        const int editorPid = self + 1;
        f.app(u"editor"_s, editorPid, "Editor");
        f.app(QString(About::TaskManagerId), self, "Task Manager");
        f.pss(editorPid, 128);
        f.pss(self, 128);
        const auto scope = u"/user.slice/user-%1.slice/user@%1.service/app.slice/app-editor-123.scope"_s.arg(f.paths.uid);
        f.process(editorPid, scope.toLatin1());

        About::AboutWindow window(f.paths);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        window.show();
        window.activateWindow();
        auto *tree = window.m_apps;
        QTRY_COMPARE(tree->model()->rowCount(), 3);
        const auto row = [&](int i) { return tree->model()->index(i, 0); };
        QCOMPARE(row(0).data().toString(), u"Editor"_s);
        QCOMPARE(row(2).data().toString(), u"Task Manager"_s);
        tree->setCurrentIndex(row(1));
        QVERIFY(!window.m_endTask->isEnabled());
        tree->setCurrentIndex(row(2));
        QVERIFY(window.m_endTask->isEnabled());
        QVERIFY(window.m_closeApplication->isEnabled());
        QVERIFY(!window.m_tasks);
        tree->setCurrentIndex(row(0));
        QVERIFY(window.m_endTask->isEnabled());
        QVERIFY(window.m_closeApplication->isEnabled());
        QVERIFY(!window.m_tasks);

        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QTest::keyClick(tree, Qt::Key_Delete);
        QVERIFY(!window.m_endTask->isEnabled());
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *confirm = window.findChild<QMessageBox *>();
        QVERIFY(confirm->text().startsWith(u"End Editor?"_s));
        QCOMPARE(confirm->defaultButton(), confirm->button(QMessageBox::Cancel));
        QTest::keyClick(confirm, Qt::Key_Return);
        QTRY_VERIFY(!window.findChild<QMessageBox *>());
        QVERIFY(window.m_endTask->isEnabled());
        QCOMPARE(f.sessionReads.load(), 1);
        QVERIFY(f.sent.isEmpty());
    }

    void endTaskWindowlessMenu()
    {
        const bool hasDisplay = qEnvironmentVariableIsSet("DISPLAY") || qEnvironmentVariableIsSet("WAYLAND_DISPLAY");
        if (!hasDisplay)
            qputenv("DISPLAY", ":ptm-windowless-test");
        const auto restoreDisplay = qScopeGuard([&] {
            if (!hasDisplay)
                qunsetenv("DISPLAY");
        });
        const auto executable = QFileInfo(QStandardPaths::findExecutable(u"sleep"_s)).canonicalFilePath();
        QVERIFY(!executable.isEmpty());
        QProcess selected;
        QProcess sibling;
        const auto cleanup = qScopeGuard([&] {
            for (auto *child : {&selected, &sibling}) {
                if (child->state() != QProcess::NotRunning) {
                    child->kill();
                    child->waitForFinished();
                }
            }
        });
        for (auto *child : {&selected, &sibling}) {
            child->start(executable, {u"30"_s});
            QVERIFY(child->waitForStarted());
        }

        TestWindowTasks noWindows;
        About::AboutWindow window(About::systemPaths());
        window.m_taskPlugin = &noWindows;
        window.m_timer->disconnect(&window);
        auto source = About::systemEndTaskSource(About::systemPaths());
        source.attributedPids = {}; // The app below has no desktop entry.
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(source);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_VERIFY(window.m_samplingCadence && !window.m_refreshActive && !window.m_immediateSamplePending);

        About::AppMemory app;
        app.id = u"test-owned-windowless"_s;
        app.name = u"Windowless Test App"_s;
        const auto pid = QString::number(selected.processId());
        app.pids.insert(pid);
        app.controlExecutables.insert(pid, executable);
        About::AboutWindow::Refresh refresh{};
        refresh.task.page = About::AboutWindow::Page::Applications;
        refresh.memory.emplace().apps = {app};
        window.m_watcher.setFuture(QtFuture::makeReadyValueFuture(std::move(refresh)));
        auto *tree = window.m_apps;
        // The initial sample may already have one row for the system.
        QTRY_COMPARE(tree->model()->index(0, 0).data().toString(), app.name);
        QCOMPARE(tree->model()->rowCount(), 1);
        const auto row = tree->model()->index(0, 0);
        requestContextMenu(tree, tree->visualRect(row).center());
        QTRY_VERIFY(window.m_applicationMenu && window.m_applicationMenu->isVisible());
        QVERIFY(!noWindows.model);
        QCOMPARE(noWindows.creations, 0);
        QVERIFY(window.m_closeApplication->isEnabled());
        QVERIFY(window.m_endTask->isEnabled());
        QVERIFY(!window.m_tasks);
        auto *menu = window.m_applicationMenu;
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(window.m_endTask).center());
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *confirm = window.findChild<QMessageBox *>();
        QVERIFY(confirm->text().startsWith(u"End Windowless Test App?"_s));
        for (auto *button : confirm->buttons()) {
            if (confirm->buttonRole(button) == QMessageBox::DestructiveRole)
                button->click();
        }
        QTRY_COMPARE(selected.state(), QProcess::NotRunning);
        QCOMPARE(selected.exitCode(), SIGKILL);
        QCOMPARE(sibling.state(), QProcess::Running);
        QTRY_VERIFY(!window.m_endingTask);
    }

    void steamNames()
    {
        Fixture f;
        f.app(u"steam"_s, 1, "Client", "Exec=/bin/steam\n");
        f.app(u"shortcut"_s, 2, "Game", "Exec=steam steam://rungameid/42\nStartupWMClass=steam_app_42\n");
        f.app(u"steam_app_42"_s, 3, "Other", "Exec=/bin/other\n");
        About::MemoryCollector collector(f.paths);
        About::ForeignClose picker;
        TestWindowTasks tasks;
        QObject owner;
        tasks.create(&owner);
        picker.appRole = tasks.appId;
        tasks.foreign(1, u"steam"_s);
        tasks.foreign(2, u"steam_app_42"_s);
        tasks.foreign(3, u"steam_app_43"_s, 1);
        tasks.foreign(4, {}, 2);
        using Match = About::ForeignClose;
        const auto match = [&](int i) { return picker.match(tasks.find(i)->index()); };
        for (const auto &id : {u"steam"_s, u"steam/42"_s, u"steam_app_42"_s}) {
            picker.names = collector.windowNames(id).value();
            QCOMPARE(match(1), id == u"steam" ? Match::Selected : Match::Other);
            QCOMPARE(match(2), id == u"steam/42" ? Match::Selected : Match::Other);
            QCOMPARE(match(3), Match::Other);
            QCOMPARE(match(4), match(2));
        }
    }

    void steamWindowConflict_data()
    {
        QTest::addColumn<QString>("row");
        QTest::addColumn<QString>("name");
        QTest::newRow("game") << u"steam"_s << u"steam_app_42"_s;
        QTest::newRow("suffix") << u"steam"_s << u"steam_app_42.desktop"_s;
        QTest::newRow("other") << u"steam"_s << u"other"_s;
        QTest::newRow("flatpak") << u"com.valvesoftware.Steam"_s << u"steam_app_42"_s;
        QTest::newRow("reverse") << u"steam/42"_s << u"com.valvesoftware.Steam"_s;
    }

    void steamWindowConflict()
    {
        QFETCH(QString, row);
        QFETCH(QString, name);
        EndTaskFixture f;
        const auto app = closeRow(row, {41001});
        f.process(41001);
        TestWindowTasks tasks;
        tasks.onCreate = [&] { tasks.add(41001, name); };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(tasks.creations == 1);
        QTRY_VERIFY(window.m_closes.isEmpty());
        QVERIFY(tasks.closed.isEmpty());
        QVERIFY(f.sent.isEmpty());
    }

    void steamWindowBatch_data()
    {
        QTest::addColumn<QByteArray>("change");
        for (const auto *kind : {"exe", "name", "stable"})
            QTest::newRow(kind) << QByteArray(kind);
    }

    void steamWindowBatch()
    {
        QFETCH(QByteArray, change);
        EndTaskFixture f;
        const auto app = closeRow(u"steam"_s, {41001, 41002});
        f.process(41001);
        f.process(41002);
        f.source.attributedPids = [pids = app.pids](const QString &, const auto &) { return pids; };
        TestWindowTasks tasks;
        tasks.onCreate = [&] {
            tasks.add(41001, app.id);
            tasks.add(41002, app.id);
        };
        tasks.onClose = [&] {
            if (tasks.closed.size() != 1)
                return;
            if (change == "exe")
                f.process(41002, "/app-steam-app42-41002.scope", {}, u"/usr/bin/true"_s);
            if (change == "name")
                tasks.find(41002)->setData(u"nativegame"_s, tasks.appId);
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(tasks.creations == 1);
        QTRY_VERIFY(window.m_closes.isEmpty());
        QCOMPARE(tasks.closed.size(), change == "stable" ? 2 : 1);
        QCOMPARE(tasks.closed.first(), u"41001"_s);
        QVERIFY(f.sent.isEmpty());
    }

    void gameClose_data()
    {
        QTest::addColumn<QString>("mode");
        for (const auto *mode : {"kwin","kwin-empty","labwc","labwc-empty","labwc-unknown"})
            QTest::newRow(mode) << QString::fromLatin1(mode);
    }

    void gameClose()
    {
        QFETCH(QString, mode);
        EndTaskFixture f;
        const auto game = closeRow(u"steam/42"_s, {41001});
        f.process(41001);
        const bool foreign = mode.startsWith(u"labwc");
        const bool empty = mode.endsWith(u"empty");
        TestWindowTasks tasks;
        tasks.list = foreign ? TestWindowTasks::Foreign : TestWindowTasks::KWin;
        tasks.onCreate = [&] {
            if (empty) return;
            if (foreign) tasks.foreign(1, mode.endsWith(u"unknown") ? QString() : u"steam_app_42"_s);
            else tasks.add(game);
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {game});
        selectCloseRow(window, game.name);
        window.m_closeApplication->trigger();
        if (empty) {
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            auto *box = window.findChild<QMessageBox *>();
            QCOMPARE(box->standardButtons(), QMessageBox::Ok);
            QVERIFY(box->text().contains(u"no open windows") && box->text().contains(u"End Task"));
            box->accept();
        } else {
            if (foreign) {
                QTRY_VERIFY(window.findChild<QListWidget *>(u"closeChoices"_s));
                auto *list = window.findChild<QListWidget *>(u"closeChoices"_s);
                auto *dialog = list->window();
                if (mode.endsWith(u"unknown")) {
                    QCOMPARE(list->item(0)->checkState(), Qt::Unchecked);
                    QVERIFY(!dialog->findChild<QPushButton *>(u"noneOfThese"_s)->isVisible());
                    list->item(0)->setCheckState(Qt::Checked);
                }
                QCOMPARE(list->item(0)->checkState(), Qt::Checked);
                dialog->findChild<QPushButton *>(u"closeSelected"_s)->click();
            }
            QTRY_COMPARE(tasks.closed.size(), 1);
            if (tasks.model) tasks.remove(foreign ? 1 : 41001);
            QVERIFY(window.m_closes.isEmpty());
            QVERIFY(!window.findChild<QMessageBox *>());
        }
        checkCloseReleased(window, tasks, f);
        QVERIFY(f.sent.isEmpty());
    }

    void steamQuestions_data()
    {
        QTest::addColumn<int>("asked");
        QTest::addColumn<int>("games");
        for (int i = 0; i <= 2; ++i) {
            QTest::newRow(qPrintable(QString("end-%1").arg(i))) << -1 << i;
            QTest::newRow(qPrintable(QString("tray-%1").arg(i))) << i << 1;
        }
        QTest::newRow("other") << -1 << -1;
        QTest::newRow("flatpak") << -2 << 1;
    }

    void steamQuestions()
    {
        QFETCH(int, asked);
        QFETCH(int, games);
        EndTaskFixture f;
        auto client = closeRow(asked == -2 ? u"com.valvesoftware.Steam"_s : games < 0 ? u"other"_s : u"steam"_s, {41001});
        client.name = games < 0 ? u"Steam"_s : u"Client"_s;
        f.process(41001);
        f.app(client.id, 41001, "Client", "Exec=/opt/steam\n");
        TestWindowTasks tasks;
        tasks.list = TestWindowTasks::Foreign;
        tasks.onCreate = [&] {
            tasks.foreign(1, client.id);
            tasks.foreign(2, client.id);
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        QList<About::AppMemory> rows{client};
        if (games) {
            auto game = closeRow(u"steam/42"_s, {41002});
            game.name = u"Example"_s;
            rows.append(game);
        }
        if (games > 1) rows.append(closeRow(u"steam/43"_s, {41003}));
        publishCloseRows(window, rows);
        if (asked < 0) {
            window.endApplication(client.id);
        } else {
            selectCloseRow(window, client.name);
            window.m_closeApplication->trigger();
            QTRY_VERIFY(window.findChild<QListWidget *>(u"closeChoices"_s));
            auto *dialog = window.findChild<QListWidget *>(u"closeChoices"_s)->window();
            for (int n = 2; n > asked; --n) tasks.remove(n);
            dialog->findChild<QPushButton *>(u"closeSelected"_s)->click();
            QCOMPARE(tasks.closed.size(), asked);
            for (int n = asked; n; --n) tasks.remove(n);
            if (auto *request = window.m_closes.value(client.id)) window.advanceClose(request);
        }
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *box = window.findChild<QMessageBox *>();
        QCOMPARE(box->defaultButton(), box->button(QMessageBox::Cancel));
        QCOMPARE(box->text().contains(u"Save your progress"), games > 0);
        QCOMPARE(box->text().contains(u"Example won't"), games == 1);
        QCOMPARE(box->text().contains(u"Running games won't"), games == 2);
        if (asked >= 0) {
            QVERIFY(box->text().contains(u"system tray"));
            QCOMPARE(box->text().contains(u"window closed"), asked == 1);
            QCOMPARE(box->text().contains(u"windows closed"), asked == 2);
            QCOMPARE(box->text().contains(u"can't see"), asked == 0);
        }
        box->reject();
        QVERIFY(f.sent.isEmpty());
    }

    void foreignNames()
    {
        Fixture f;
        f.paths.desktops = {u"LXQt"_s};
        f.write(u"bin/paint"_s, "program");
        const auto bin = QFile::encodeName(f.dir.filePath(u"bin/"_s));
        QVERIFY(QFile::link(u"paint"_s, f.dir.filePath(u"bin/brush"_s)));
        f.app(u"org.test.Draw"_s, 1, "Draw", "Exec=" + bin + "brush\nStartupWMClass=Painter\n");
        f.app(u"second"_s, 2, "Second", "Exec=" + bin + "paint\nStartupWMClass=Common\n");
        f.app(u"editor"_s, 3, "Editor", "Exec=/bin/edit\nStartupWMClass=Common\n");
        f.app(u"flat1"_s, 4, "Flat 1", "Exec=/bin/flatpak run one\n");
        f.app(u"flat2"_s, 5, "Flat 2", "Exec=/bin/flatpak run two\n");
        f.app(u"hidden"_s, 6, "Hidden", "Exec=/bin/edit\nStartupWMClass=Painter\nNoDisplay=true\n");
        f.app(u"browser"_s, 7, "Browser", "Exec=/bin/web %U\nStartupWMClass=BrowserMain\n");
        f.app(u"mail"_s, 8, "Mail", "Exec=/bin/web --app-id=mail\nStartupWMClass=crx_mail\n");
        f.app(u"jailed-a"_s, 9, "A", "Exec=/bin/runner a\nStartupWMClass=AppA\n");
        f.app(u"jailed-b"_s, 10, "B", "Exec=/bin/runner b\nStartupWMClass=AppB\n");
        About::MemoryCollector collector(f.paths);
        About::ForeignClose picker;
        TestWindowTasks tasks;
        QObject tasksHolder;
        tasks.create(&tasksHolder);
        picker.appRole = tasks.appId;
        picker.names = collector.windowNames(u"org.test.Draw"_s).value();
        using Match = About::ForeignClose;
        const auto add = [&](int n, const QString &name, int parent = 0) {
            tasks.foreign(n, name, parent);
            return picker.match(tasks.find(n)->index());
        };
        QCOMPARE(add(1, u"ORG.TEST.Draw"_s), Match::Selected);
        QCOMPARE(add(2, u"brush"_s), Match::Selected);
        QCOMPARE(add(3, u"pAint"_s), Match::Selected);
        QCOMPARE(add(4, u"Draw"_s), Match::Selected);
        QCOMPARE(add(5, u"Painter"_s), Match::Selected);
        QCOMPARE(add(6, u"Common"_s), Match::Ambiguous);
        QCOMPARE(add(7, u"second"_s), Match::Selected);
        QCOMPARE(add(8, {}, 1), Match::Selected);
        QCOMPARE(add(9, u"editor"_s), Match::Other);
        QCOMPARE(add(10, u"Draw"_s, 9), Match::Conflict);
        QCOMPARE(add(11, {}, 9), Match::Other);
        QCOMPARE(add(12, {}), Match::Unknown);
        QCOMPARE(add(13, u"missing"_s, 8), Match::Selected);
        picker.names = collector.windowNames(u"flat1"_s).value();
        QCOMPARE(add(14, u"flatpak"_s), Match::Ambiguous);
        QCOMPARE(add(15, u"flat2"_s), Match::Other);
        QCOMPARE(add(16, u"flat1"_s), Match::Selected);
        picker.names = collector.windowNames(u"browser"_s).value();
        QCOMPARE(add(17, u"crx_mail"_s), Match::Other);
        QCOMPARE(add(18, u"web"_s), Match::Ambiguous);
        picker.names = collector.windowNames(u"mail"_s).value();
        QCOMPARE(add(19, u"BrowserMain"_s), Match::Other);
        QCOMPARE(add(20, u"crx_mail"_s), Match::Selected);
        picker.names = collector.windowNames(u"jailed-a"_s).value();
        QCOMPARE(add(21, u"AppB"_s), Match::Other);
        QCOMPARE(add(22, u"runner"_s), Match::Ambiguous);
        QCOMPARE(add(23, u"AppA"_s), Match::Selected);
    }

    void endDuringClosePreparation_data()
    {
        QTest::addColumn<bool>("foreign");
        QTest::newRow("labwc") << true;
        QTest::newRow("kwin") << false;
    }

    void endDuringClosePreparation()
    {
        QFETCH(bool, foreign);
        EndTaskFixture f;
        const auto app = closeRow(u"editor"_s, {41001});
        const auto other = closeRow(u"other"_s, {41003});
        f.process(41001);
        f.process(41003);
        TestWindowTasks tasks;
        tasks.list = foreign ? TestWindowTasks::Foreign : TestWindowTasks::KWin;
        tasks.onCreate = [&] {
            if (foreign)
                tasks.foreign(1, app.id);
            else
                tasks.add(app);
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app, other});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        // Finish the worker without delivering its queued result. End Task
        // starts before the plugin has identified the window list.
        QVERIFY(stepsDone());
        QVERIFY(window.m_closes.contains(app.id) && !window.m_tasks);
        window.endApplication(other.id);
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *box = window.findChild<QMessageBox *>();
        QCOMPARE(box->windowTitle(), u"End Task"_s);
        if (foreign) {
            QTRY_VERIFY(window.m_closes.isEmpty());
            QVERIFY(!window.findChild<QListWidget *>(u"closeChoices"_s));
            QVERIFY(tasks.closed.isEmpty());
        } else {
            // KWin still handles an unrelated row independently.
            QTRY_COMPARE(tasks.closed, QStringList{u"41001"_s});
            window.cancelClose(app.id);
        }
        box->reject();
        QTRY_VERIFY(!window.m_endingTask && !window.findChild<QMessageBox *>());
        checkCloseReleased(window, tasks, f);
        QVERIFY(f.sent.isEmpty());
    }

private:
    // Short times for the window, which can't move its own timers.
    struct ShortLimits {
        const About::Limits::Values before = About::Limits::values;
        explicit ShortLimits(std::chrono::milliseconds whole = std::chrono::milliseconds(1000)) { About::Limits::values = {std::chrono::milliseconds(150), whole, std::chrono::milliseconds(300), whole / 2, whole / 2}; }
        ~ShortLimits() { About::Limits::values = before; }
    };

    // An app with two processes, and all that the pages read about them.
    struct StallFixture : EndTaskFixture {
        int busy = 100;
        StallFixture()
        {
            write(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemFree: 300 kB\nMemAvailable: 400 kB\n");
            write(u"proc/swaps"_s, "Filename Type Size Used Priority\n");
            tick();
            for (int pid : {20, 21}) {
                const auto unit = u"/user.slice/user-%1.slice/user@%1.service/app.slice/app-editor-123.scope"_s.arg(paths.uid);
                process(pid, unit.toUtf8());
                command(pid, "editor", "editor\0"_ba, paths.uid);
                pss(pid, 100);
            }
            app(u"editor"_s, 20, "Editor", "Exec=/usr/bin/sleep\n");
            write(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/app-editor-123.scope/cgroup.procs"_s.arg(paths.uid), "20\n21\n");
        }
        void tick()
        {
            busy += 10;
            const auto line = QByteArray::number(busy) + " 0 0 " + QByteArray::number(busy * 9) + '\n';
            write(u"proc/stat"_s, "cpu " + line + "cpu0 " + line + "intr 0\n");
        }
        // So that all entries are looked at again.
        void newEntry(const QString &id) { write(u"usr/share/applications/"_s + id + u".desktop"_s, "[Desktop Entry]\nType=Application\nName=New\nExec=/none\n"); }
    };

    static void update(Window &window, StallFixture &f)
    {
        f.tick();
        window.refresh();
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
    }
    // As many updates as the check after a stall needs.
    static bool updatesUntil(Window &window, StallFixture &f, const std::function<bool()> &done)
    {
        for (int i = 0; i < 100 && !done(); ++i) {
            update(window, f);
            QTest::qWait(10);
        }
        return done();
    }

private Q_SLOTS:
    void stalledApplications_data()
    {
        QTest::addColumn<bool>("warm");
        QTest::newRow("from the start") << false;
        QTest::newRow("later") << true;
    }

    // Everything but the apps goes on, and the last rows stay (#654, #713, #718).
    void stalledApplications()
    {
        QFETCH(bool, warm);
        const ShortLimits limits;
        StallFixture f;
        Barrier barrier("list", "/usr/share/applications");
        if (warm)
            barrier.open();
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        if (warm) {
            QCOMPARE(window.m_apps->model()->rowCount(), 2);
            selectCloseRow(window, u"Editor"_s);
            QVERIFY(window.m_endTask->isEnabled() && !window.m_appsNotice->isVisible());
            barrier.close();
            f.newEntry(u"new"_s);
            update(window, f);
        }
        QVERIFY(barrier.reached());
        QCOMPARE(window.m_total->text(), u"1.0 MB"_s);
        QVERIFY(window.m_available->text() != u"Unavailable"_s && window.m_available->text() != u"Reading…"_s);
        QVERIFY(window.m_swap->text() != u"Reading…"_s);
        QVERIFY(window.m_appsNotice->isVisible() && window.m_appsNotice->text().contains(u"right now"));
        QVERIFY(window.m_appsNotice->toolTip().isEmpty());
        QCOMPARE(window.m_apps->model()->rowCount(), warm ? 2 : 0);
        QVERIFY(!window.m_endTask->isEnabled() && !window.m_closeApplication->isEnabled());
        QVERIFY(!window.m_tasks);
        if (warm) {
            window.m_apps->setFocus();
            QTest::keyClick(window.m_apps, Qt::Key_Delete);
            window.endApplication(u"editor"_s);
            QVERIFY(!window.m_endingTask && !window.findChild<QMessageBox *>());
        }
        // The graphs have no gap from now on, and nothing piles up.
        const auto cpu = window.m_cpuHistory.size(), memory = window.m_memoryHistory.size();
        QElapsedTimer time;
        time.start();
        for (int i = 0; i < 3; ++i)
            update(window, f);
        QVERIFY(time.elapsed() < 600);
        QCOMPARE(window.m_cpuHistory.size(), cpu + 3);
        QCOMPARE(window.m_memoryHistory.size(), memory + 3);
        for (int i = 0; i < 3; ++i) {
            window.selectPage(Window::Page::Memory);
            window.selectPage(Window::Page::Processes);
            window.selectPage(Window::Page::Applications);
            QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        }
        QCOMPARE(barrier.waiting(), 1);
        const int visits = barrier.visits();
        barrier.open();
        QTest::qWait(50);
        QCOMPARE(barrier.visits(), visits); // Nobody has asked.
        QVERIFY(updatesUntil(window, f, [&] { return !window.m_appsNotice->isVisible(); }));
        QCOMPARE(window.m_apps->model()->rowCount(), 2);
        selectCloseRow(window, u"Editor"_s);
        QVERIFY(window.m_endTask->isEnabled());
    }

    void cpuAfterStall_data()
    {
        QTest::addColumn<bool>("leave");
        QTest::addColumn<int>("action");
        QTest::newRow("stay") << false << 0;
        QTest::newRow("leave and return") << true << 0;
        QTest::newRow("after an action") << false << 1;
        QTest::newRow("after an action, one result lost") << false << 2;
    }

    // The first update after a stall has no CPU figures, and doesn't measure from
    // the check, whose result is thrown away (#771). The update after an action
    // otherwise keeps the figures in the table, but not those from before (#774).
    void cpuAfterStall()
    {
        QFETCH(bool, leave);
        QFETCH(int, action);
        const ShortLimits limits;
        StallFixture f;
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        const auto cpu = [&] {
            const auto *model = window.m_apps->model();
            for (int row = 0; row < model->rowCount(); ++row) {
                QStringList cells;
                for (int col = 0; col < model->columnCount(); ++col)
                    cells += model->index(row, col).data().toString();
                if (cells.contains(u"Editor"_s))
                    return cells.contains(u"—"_s) ? u"—"_s : cells.value(cells.indexOf(QRegularExpression(u".*%"_s)));
            }
            return QString();
        };
        QCOMPARE(cpu(), u"—"_s);
        update(window, f);
        QCOMPARE(cpu(), u"0.0%"_s);
        {
            Barrier barrier("list", "/usr/share/applications");
            f.newEntry(u"new"_s);
            update(window, f);
            QVERIFY(barrier.reached());
            QVERIFY(window.m_appsNotice->isVisible() && !window.m_refreshPssOnNextSample);
            if (leave) {
                window.selectPage(Window::Page::Memory);
                window.selectPage(Window::Page::Applications);
                QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
                // It had no apps, so the next one still has to begin anew.
                QVERIFY(window.m_appsNotice->isVisible() && window.m_refreshPssOnNextSample);
            }
        }
        const auto refresh = [&] {
            f.tick();
            window.restartSampling(false);
            QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        };
        if (action) {
            // An update starts the check. The next one is that of the action.
            for (int i = 0; i < 100 && !window.m_appReader->reader().available(); ++i) {
                QTest::qWait(10);
                if (!window.m_appReader->reader().now().busy && !window.m_appReader->reader().available())
                    update(window, f);
            }
            QVERIFY(window.m_appReader->reader().available() && window.m_appsNotice->isVisible());
            QCOMPARE(cpu(), u"0.0%"_s);
            if (action == 2) {
                using namespace std::chrono_literals;
                QVERIFY(window.m_appReader->read({About::Limits::now() + 1s}, {}, About::MemoryCollector::PssMode::Scheduled, {}).value);
                // So the next one measures from there, with half of what was busy.
                f.write(u"proc/20/stat"_s, "20 (editor) S 1 1 1" + QByteArray(" 0").repeated(7) + " 5" + QByteArray(" 0").repeated(7) + " 77 0 0\n");
            }
            refresh();
            QVERIFY(!window.m_appsNotice->isVisible());
        } else {
            QVERIFY(updatesUntil(window, f, [&] { return !window.m_appsNotice->isVisible(); }));
        }
        const auto first = action == 2 ? u"5.0%"_s : u"—"_s;
        QCOMPARE(cpu(), first);
        if (action) { // Another one keeps what is there.
            refresh();
            QCOMPARE(cpu(), first);
        }
        QVERIFY(!window.m_refreshPssOnNextSample);
        update(window, f);
        QCOMPARE(cpu(), u"0.0%"_s);
        refresh();
        QCOMPARE(cpu(), u"0.0%"_s);
    }

    void endTaskWhileClosing_data()
    {
        QTest::addColumn<int>("step");
        QTest::addColumn<bool>("later");
        for (const bool later : {false, true}) {
            const char *how = later ? "after Preferences" : "close";
            QTest::addRow("preparing-%s", how) << 0 << later;
            QTest::addRow("question-%s", how) << 1 << later;
            QTest::addRow("sending-%s", how) << 2 << later;
        }
    }

    // Once the window closes, or hides until Preferences is done, End Task asks
    // nothing and ends nothing more (#772).
    void endTaskWhileClosing()
    {
        QFETCH(int, step);
        QFETCH(bool, later);
        StallFixture f;
        // The session is asked for while preparing, and a program before each signal.
        Barrier barrier("program");
        if (step != 0)
            barrier.open();
        f.source.sendSignal = [&, send = f.source.sendSignal](int fd, int number) {
            barrier.close();
            return send(fd, number);
        };
        const auto join = qScopeGuard([&] {
            barrier.open();
            QVERIFY(stepsDone());
        });
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        const auto app = closeRow(u"editor"_s, {20, 21});
        publishCloseRows(window, {app});
        window.endApplication(app.id);
        if (step != 0) {
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            auto *question = window.findChild<QMessageBox *>();
            for (auto *button : question->buttons()) {
                if (step == 2 && question->buttonRole(button) == QMessageBox::DestructiveRole)
                    button->click();
            }
        }
        if (step != 1)
            QVERIFY(barrier.reached());
        const auto guard = window.m_endGuard;
        if (later) {
            window.ensurePrivAction();
            window.deferQuitForPrivAction();
        } else {
            window.close();
        }
        QVERIFY(guard->cancelled() && !window.m_endingTask);
        barrier.open();
        QVERIFY(stepsDone());
        QTest::qWait(30);
        QVERIFY(!window.findChild<QMessageBox *>());
        QCOMPARE(f.sent.size(), step == 2 ? 1 : 0);
    }

    // The list of apps answers in time, but then the processes don't. The names are
    // gone, and the page says so (#773).
    void namesOutOfTime()
    {
        const auto before = About::Limits::values;
        const auto back = qScopeGuard([&] {
            onNamespace = {};
            About::Limits::values = before;
        });
        using namespace std::chrono_literals;
        About::Limits::values = {2000ms, 4000ms, 300ms, 1000ms, 1000ms};
        StallFixture f;
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        window.selectPage(Window::Page::Processes);
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        auto *notice = window.m_processPage->findChild<QLabel *>(u"processNotice"_s);
        QVERIFY(!notice->isVisible());
        QCOMPARE(window.m_appInfo.state, About::AppInfo::Current);
        std::atomic_int asked = 0;
        onNamespace = [&] {
            if (!asked++)
                moveClock(1100ms); // Too late for names, and no stall.
        };
        f.newEntry(u"new"_s);
        update(window, f);
        QVERIFY(asked);
        QVERIFY(window.m_processReader->reader().available() && !window.m_processesStalled);
        QVERIFY(notice->isVisible() && notice->text().contains(u"names"));
        update(window, f);
        QVERIFY(!notice->isVisible());
        QCOMPARE(window.m_appInfo.state, About::AppInfo::Current);
    }

    // Hidden, or on another page, nothing is read for a check (#752).
    void stallWhileHidden()
    {
        const ShortLimits limits;
        StallFixture f;
        Barrier barrier("list", "/usr/share/applications");
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        QVERIFY(barrier.reached());
        for (const bool graphs : {true, false}) {
            if (!graphs)
                window.applySettings({false, window.m_defaultInterval, {false, false, false, false, false, false}});
            window.hide();
            QTRY_VERIFY(!window.m_refreshActive);
            barrier.open();
            const int visits = barrier.visits();
            for (int i = 0; i < 3 && window.recording(); ++i)
                update(window, f);
            QTest::qWait(30);
            QCOMPARE(barrier.visits(), visits);
            window.show();
            QTRY_VERIFY(!window.m_refreshActive);
            if (graphs) { // The check begins, and waits again.
                barrier.close();
                QVERIFY(updatesUntil(window, f, [&] { return barrier.waiting() == 1; }));
                QTest::qWait(200);
                QVERIFY(!window.m_appReader->reader().available());
            }
        }
        QVERIFY(updatesUntil(window, f, [&] { return !window.m_appsNotice->isVisible(); }));
    }

    // Names cost no rows, and a process that doesn't answer costs no graphs (#753, #756).
    void stalledProcesses()
    {
        const ShortLimits limits;
        StallFixture f;
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        window.selectPage(Window::Page::Processes);
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        auto *table = window.m_processPage->findChild<QTableView *>();
        auto *notice = window.m_processPage->findChild<QLabel *>(u"processNotice"_s);
        const auto names = [&] {
            int count = 0;
            for (int row = 0; row < table->model()->rowCount(); ++row) {
                for (int col = 0; col < table->model()->columnCount(); ++col)
                    count += table->model()->index(row, col).data().toString() == u"Editor";
            }
            return count;
        };
        QCOMPARE(table->model()->rowCount(), 2);
        QCOMPARE(names(), 2);
        QVERIFY(!notice->isVisible());
        {
            Barrier barrier("list", "/usr/share/applications");
            f.newEntry(u"new"_s);
            update(window, f);
            QVERIFY(barrier.reached());
            QCOMPARE(table->model()->rowCount(), 2);
            QCOMPARE(names(), 0);
            QVERIFY(notice->isVisible() && notice->text().contains(u"names"));
            // The page goes on: a process that ends goes away.
            QVERIFY(QDir(f.dir.filePath(u"proc/21"_s)).removeRecursively());
            update(window, f);
            QCOMPARE(table->model()->rowCount(), 1);
            barrier.open();
            QVERIFY(updatesUntil(window, f, [&] { return names() == 1; }));
            QVERIFY(!notice->isVisible());
        }
        {
            Barrier barrier("memory", "20");
            QVERIFY(updatesUntil(window, f, [&] { return barrier.waiting() == 1; }));
            QVERIFY(notice->isVisible() && notice->text().contains(u"doesn't answer"));
            QCOMPARE(table->model()->rowCount(), 1);
            QCOMPARE(names(), 1);
            const auto points = window.m_cpuHistory.size();
            for (int i = 0; i < 3; ++i)
                update(window, f);
            QCOMPARE(window.m_cpuHistory.size(), points + 3);
            QVERIFY(window.m_appReader->ticket());
            f.newEntry(u"other"_s);
            barrier.open();
            QVERIFY(updatesUntil(window, f, [&] { return !notice->isVisible(); }));
        }
        QCOMPARE(names(), 1);
    }

    // The first signal is out when the check of the next process gets stuck (#758).
    void endTaskGetsStuck()
    {
        const ShortLimits limits(std::chrono::milliseconds(500));
        StallFixture f;
        Barrier barrier("program");
        barrier.open();
        f.source.sendSignal = [&](int fd, int number) {
            f.sent.append({f.handles.value(fd), number});
            barrier.close();
            return 0;
        };
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        window.show();
        QTRY_VERIFY(window.m_apps->model()->rowCount() == 2 && !window.m_refreshActive && !window.m_immediateSamplePending);
        window.endApplication(u"editor"_s);
        const auto box = [&] {
            for (auto *message : window.findChildren<QMessageBox *>()) {
                if (message->isVisible())
                    return message;
            }
            return static_cast<QMessageBox *>(nullptr);
        };
        QTRY_VERIFY(box());
        for (auto *button : box()->buttons()) {
            if (box()->buttonRole(button) == QMessageBox::DestructiveRole)
                button->click();
        }
        QVERIFY(barrier.reached());
        QTRY_VERIFY(box() && box()->text().contains(u"can't be verified"));
        QVERIFY2(box()->text().startsWith(u"Termination requested for 1 "), qPrintable(box()->text()));
        box()->accept();
        QTRY_VERIFY(!box());
        QVERIFY(!window.m_endingTask);
        // Again: this app has a check that is stuck.
        window.endApplication(u"editor"_s);
        QTRY_VERIFY_WITH_TIMEOUT(box(), 200);
        QVERIFY(box()->text().contains(u"can't be verified"));
        box()->accept();
        barrier.open();
        QTest::qWait(50);
        QCOMPARE(f.sent.size(), 1);
    }

    // A stall comes and goes while the question of End Task is open (#712).
    void stallDuringQuestion()
    {
        const ShortLimits limits;
        StallFixture f;
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        f.source.ticket = [&] { return window.m_appReader->ticket(); };
        f.source.whileTicket = [&](quint64 ticket, const auto &send) { return window.m_appReader->whileTicket(ticket, send); };
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        window.show();
        QTRY_VERIFY(window.m_apps->model()->rowCount() == 2 && !window.m_refreshActive && !window.m_immediateSamplePending);
        window.endApplication(u"editor"_s);
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        QPointer<QMessageBox> question = window.findChild<QMessageBox *>();
        {
            Barrier barrier("list", "/usr/share/applications");
            f.newEntry(u"new"_s);
            update(window, f);
            QVERIFY(barrier.reached());
            QVERIFY(question && question->isVisible());
        }
        QVERIFY(updatesUntil(window, f, [&] { return window.m_appReader->ticket().has_value(); }));
        for (auto *button : question->buttons()) {
            if (question->buttonRole(button) == QMessageBox::DestructiveRole)
                button->click();
        }
        QTRY_VERIFY(!question);
        auto *message = window.findChild<QMessageBox *>();
        QVERIFY(message && message->text().contains(u"can't be verified right now"));
        QVERIFY(f.sent.isEmpty() && !window.m_endingTask);
        message->accept();
    }

    void stallBetweenPrograms_data()
    {
        QTest::addColumn<bool>("sameName");
        QTest::newRow("same") << true;
        QTest::newRow("other") << false;
    }

    // A process runs another program after its memory was waited for. It has the
    // same number, start and unit, and the page stays open (#759).
    void stallBetweenPrograms()
    {
        QFETCH(bool, sameName);
        const ShortLimits limits;
        StallFixture f;
        const auto unit = u"/user.slice/user-%1.slice/user@%1.service/app.slice/app-editor-123.scope"_s.arg(f.paths.uid).toUtf8();
        f.app(u"viewer"_s, 30, "Viewer", "Exec=/usr/bin/true\n");
        for (const auto &pid : {u"self"_s, u"20"_s, u"21"_s}) {
            const auto folder = f.dir.filePath(u"proc/%1/ns"_s.arg(pid));
            QVERIFY(QDir().mkpath(folder));
            QCOMPARE(::symlink("mnt:[1]", QFile::encodeName(folder + u"/mnt"_s).constData()), 0);
        }
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        window.selectPage(Window::Page::Processes);
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        auto *notice = window.m_processPage->findChild<QLabel *>(u"processNotice"_s);
        const auto app = [&](uint pid) {
            const auto rows = window.m_watcher.result().processes.value_or(QList<About::ProcessRow>());
            const auto row = std::ranges::find(rows, pid, [](const auto &row) { return row.identity.pid; });
            return row == rows.end() ? QString() : row->appName;
        };
        QCOMPARE(app(21), u"Editor"_s);
        {
            Barrier barrier("memory", "21");
            QVERIFY(updatesUntil(window, f, [&] { return barrier.waiting() == 1; }));
            f.process(21, unit, {}, u"/usr/bin/true"_s);
            if (!sameName)
                f.command(21, "true", "true\0"_ba, f.paths.uid);
        }
        QVERIFY(updatesUntil(window, f, [&] { return !notice->isVisible(); }));
        QCOMPARE(app(21), u"Viewer"_s);
        QCOMPARE(app(20), u"Editor"_s);
    }

    void stallWhilePreparing_data()
    {
        QTest::addColumn<bool>("end");
        QTest::newRow("Close") << false;
        QTest::newRow("End Task") << true;
    }

    // An action that has begun before a stall ends with it (#760).
    void stallWhilePreparing()
    {
        QFETCH(bool, end);
        const ShortLimits limits(std::chrono::milliseconds(4000));
        StallFixture f;
        QSemaphore entered, go;
        std::atomic_bool hold = true;
        const auto open = f.source.openPidfd;
        f.source.openPidfd = [&, open](int pid) {
            if (hold.exchange(false)) {
                entered.release();
                go.acquire();
            }
            return open(pid);
        };
        TestWindowTasks tasks;
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        f.source.stalls = [&] { return window.m_appReader->reader().stalls(); };
        f.source.ticket = [&] { return window.m_appReader->ticket(); };
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        window.show();
        QTRY_VERIFY(window.m_apps->model()->rowCount() == 2 && !window.m_refreshActive && !window.m_immediateSamplePending);
        selectCloseRow(window, u"Editor"_s);
        if (end)
            window.endApplication(u"editor"_s);
        else
            window.m_closeApplication->trigger();
        QVERIFY(entered.tryAcquire(1, 5000));
        {
            Barrier barrier("list", "/usr/share/applications");
            f.newEntry(u"new"_s);
            update(window, f);
            QVERIFY(barrier.reached());
        }
        QVERIFY(updatesUntil(window, f, [&] { return window.m_appReader->ticket().has_value(); }));
        go.release();
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        QVERIFY(window.findChild<QMessageBox *>()->text().contains(u"can't be verified"));
        QVERIFY(!window.findChild<QMessageBox *>()->text().contains(u"file")); // All can be read (#769).
        window.findChild<QMessageBox *>()->accept();
        QTRY_VERIFY(window.m_closes.isEmpty() && !window.m_endingTask);
        QVERIFY(f.sent.isEmpty() && tasks.closed.isEmpty());
    }

    // The update after an action says as much as any other (#767).
    void noticeAfterAction_data()
    {
        QTest::addColumn<QByteArray>("what");
        QTest::newRow("names") << "list"_ba;
        QTest::newRow("processes") << "memory"_ba;
    }
    void noticeAfterAction()
    {
        QFETCH(QByteArray, what);
        const ShortLimits limits;
        StallFixture f;
        Window window(f.paths);
        window.m_timer->disconnect(&window);
        window.show();
        QTRY_VERIFY(window.m_machine && window.m_precise && !window.m_refreshActive && !window.m_immediateSamplePending);
        window.selectPage(Window::Page::Processes);
        QTRY_VERIFY(!window.m_refreshActive && !window.m_immediateSamplePending);
        auto *notice = window.m_processPage->findChild<QLabel *>(u"processNotice"_s);
        const auto refresh = [&] {
            window.refreshProcessesAfterAction();
            QTRY_VERIFY(!window.m_refreshActive);
        };
        Barrier barrier(what);
        f.newEntry(u"new"_s);
        f.process(22); // Its memory isn't known yet, so this update reads it, too.
        f.command(22, "new", "new\0"_ba, f.paths.uid);
        f.pss(22, 5);
        refresh();
        QVERIFY(barrier.reached());
        QVERIFY(notice->isVisible() && notice->text().contains(u"right now"));
        barrier.open();
        for (int i = 0; i < 100 && notice->isVisible(); ++i) {
            refresh();
            QTest::qWait(10);
        }
        QVERIFY(!notice->isVisible());
    }

    void closeWhileStuck_data()
    {
        QTest::addColumn<QString>("who");
        for (const auto *who : {"apps", "names", "processes", "end-task", "close", "process-action"})
            QTest::newRow(who) << QString::fromLatin1(who);
    }

    // The window never waits for a thread that is stuck, and none of them uses
    // anything of it when it comes back (#654, #690).
    void closeWhileStuck()
    {
        QFETCH(QString, who);
        const bool action = who == u"end-task" || who == u"close" || who == u"process-action";
        StallFixture f;
        const auto what = action ? "program"_ba : who == u"processes" ? "memory"_ba : "list"_ba;
        Barrier barrier(what);
        barrier.open();
        auto window = std::make_unique<Window>(f.paths);
        window->m_timer->disconnect(window.get());
        window->m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        window->show();
        QTRY_VERIFY(window->m_apps->model()->rowCount() == 2 && !window->m_refreshActive && !window->m_immediateSamplePending);
        if (who == u"names" || who == u"processes" || who == u"process-action") {
            window->selectPage(Window::Page::Processes);
            QTRY_VERIFY(!window->m_refreshActive && !window->m_immediateSamplePending);
        }
        barrier.close();
        if (action) {
            if (who == u"end-task") {
                window->endApplication(u"editor"_s);
            } else if (who == u"close") {
                selectCloseRow(*window, u"Editor"_s);
                window->m_closeApplication->trigger();
            } else {
                auto *table = window->m_processPage->findChild<QTableView *>();
                table->setFocus();
                table->selectRow(0);
                QTest::keyClick(table, Qt::Key_Delete);
            }
            QVERIFY(barrier.reached());
        } else {
            f.newEntry(u"new"_s);
            for (int i = 0; i < 2 && !barrier.waiting(); ++i) {
                f.tick();
                window->refresh();
                QTest::qWait(100);
            }
            QCOMPARE(barrier.waiting(), 1);
        }
        QElapsedTimer time;
        time.start();
        window.reset();
        QVERIFY2(time.elapsed() < 500, qPrintable(QString::number(time.elapsed())));
        QVERIFY(!About::Detached::finished(std::chrono::milliseconds(1)));
        barrier.open();
        QTRY_VERIFY(About::Detached::finished(std::chrono::milliseconds(1)));
        QVERIFY(f.sent.isEmpty());
    }

    void actionsWithoutAppInfo_data()
    {
        QTest::addColumn<QString>("action");
        QTest::addColumn<bool>("recovered");
        for (const auto *name : {"kwin", "labwc", "labwc-quit", "labwc-skipped", "end-task", "steam"}) {
            for (const bool recovered : {false, true})
                QTest::addRow("%s-%s", name, recovered ? "recovered" : "gone") << QString::fromLatin1(name) << recovered;
        }
    }

    // App information goes away at the first, second, third … time that an action
    // asks for it, for good or only for a moment. From then on no window is closed
    // and nothing gets a signal (#712, #720).
    void actionsWithoutAppInfo()
    {
        QFETCH(QString, action);
        QFETCH(bool, recovered);
        const bool end = action == u"end-task", foreign = action.startsWith(u"labwc");
        const auto id = action == u"steam" ? u"steam"_s : u"editor"_s;
        // With a new number at the first question it's simply a new action.
        const int start = recovered ? 1 : 0;
        // Its answer starts a new End Task, which may work after a moment. So the
        // moment is while the question is open.
        const bool asking = recovered && action == u"labwc-skipped";
        int last = asking ? 1000 : start;
        bool finished = false;
        while (!finished && last < start + 40 + 1000 * asking) {
            EndTaskFixture f;
            f.process(41001);
            f.process(41002);
            auto app = closeRow(id, {41001, 41002});
            if (action == u"labwc-skipped") { // One that can't be verified. The answer is a new End Task.
                f.process(41003);
                app.pids.insert(u"41003"_s);
            }
            f.app(id, 41001, "Test", "Exec=/usr/bin/test-program\n");
            TestWindowTasks tasks;
            tasks.list = foreign ? TestWindowTasks::Foreign : TestWindowTasks::KWin;
            tasks.onCreate = [&] {
                if (action == u"labwc") {
                    tasks.foreign(1, id);
                    tasks.foreign(2, id);
                } else if (!foreign && !end) {
                    tasks.add(41001, id);
                    tasks.add(41002, id);
                }
            };
            std::atomic_int asked = 0, done = -1;
            std::atomic_bool changed = false;
            const auto touched = [&] { return int(tasks.closed.size() + f.sent.size()); };
            f.source.ticket = [&]() -> std::optional<quint64> {
                if (++asked <= last && !changed)
                    return 1;
                if (done < 0)
                    done = touched();
                return recovered ? std::optional<quint64>(2) : std::nullopt;
            };
            Window window(f.paths);
            window.m_taskPlugin = &tasks;
            window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
            publishCloseRows(window, {app});
            selectCloseRow(window, app.name);
            if (end)
                window.endApplication(id);
            else
                window.m_closeApplication->trigger();
            QString message;
            bool advanced = false;
            QDeadlineTimer deadline(6000);
            while (!deadline.hasExpired() && message.isEmpty()) {
                QTest::qWait(1);
                if (auto *choices = window.findChild<QListWidget *>(u"closeChoices"_s); choices && choices->window()->isVisible()) {
                    window.findChild<QPushButton *>(u"closeSelected"_s)->click();
                    continue;
                }
                if (auto *box = window.findChild<QMessageBox *>(); box && box->isVisible()) {
                    QAbstractButton *accept = nullptr;
                    for (auto *button : box->buttons()) {
                        if (box->buttonRole(button) == QMessageBox::DestructiveRole)
                            accept = button;
                    }
                    if (accept) {
                        changed = asking;
                        accept->click();
                    }
                    else
                        message = box->text();
                    continue;
                }
                auto *request = window.m_closes.value(id);
                if (request && tasks.closed.size() == 2 && tasks.model && !std::exchange(advanced, true)) {
                    for (const auto &closed : QStringList(tasks.closed))
                        tasks.remove(closed.toInt());
                    if (window.m_closes.value(id) == request)
                        window.advanceClose(request); // Doesn't wait for the timer.
                }
                if (window.m_closes.isEmpty() && !window.m_endingTask && !window.findChild<QMessageBox *>()
                    && (done >= 0 || !f.sent.isEmpty()))
                    break;
            }
            const auto text = u"%1, question %2: %3"_s.arg(action).arg(last + 1).arg(message).toUtf8();
            const auto *where = text.constData();
            QVERIFY2(!deadline.hasExpired(), where);
            finished = done < 0;
            if (finished) {
                QCOMPARE(f.sent.size(), 2);
            } else {
                QVERIFY2(message.contains(u"can't be verified"_s), where);
                QVERIFY2(touched() == done, where);
                // Whatever has gone out is said (#765).
                QCOMPARE(message.contains(u"Termination requested for %1 "_s.arg(f.sent.size())), !f.sent.isEmpty());
            }
            for (auto *box : window.findChildren<QMessageBox *>())
                box->reject();
            QTRY_VERIFY(window.m_closes.isEmpty() && !window.m_endingTask);
            ++last;
            if (asking) {
                QVERIFY(!finished);
                return;
            }
        }
        QVERIFY(finished);
        QVERIFY2(last >= (end ? 4 : 6), qPrintable(QString::number(last)));
    }

    // Without app information the last rows stay, and the page says why.
    void appsNotice()
    {
        EndTaskFixture f;
        const auto app = closeRow(u"editor"_s, {41001});
        Window window(f.paths);
        publishCloseRows(window, {app}, 1000);
        QCOMPARE(window.m_apps->model()->rowCount(), 1);
        QVERIFY(!window.m_appsNotice->isVisible());
        const auto update = [&](About::AppInfo::State state, bool known, QList<About::AppMemory> apps, quint64 total) {
            Window::Refresh refresh{};
            refresh.task.page = Window::Page::Applications;
            refresh.memory.emplace().apps = std::move(apps);
            refresh.memory->appsKnown = known;
            refresh.memory->total = total;
            refresh.appInfo = {state, state == About::AppInfo::Current ? QString() : u"/mnt/nas/"_s + QString(200, u'x') + u"/start.sh"_s};
            window.applyResult(refresh);
        };
        update(About::AppInfo::Missing, false, {}, 2000);
        QCOMPARE(window.m_apps->model()->rowCount(), 1);
        QVERIFY(window.m_total->text().startsWith(u'2')); // The rest goes on.
        QVERIFY(window.m_appsNotice->isVisible());
        QVERIFY(window.m_appsNotice->text().contains(u"can't be read"_s) && window.m_appsNotice->text().endsWith(u"start.sh"_s));
        QVERIFY(window.m_appsNotice->toolTip().contains(QString(200, u'x')));
        const int width = window.minimumWidth();
        QVERIFY(window.m_appsNotice->minimumSizeHint().width() <= width);
        window.selectPage(Window::Page::Processes); // Made only now.
        auto *notice = window.m_processPage->findChild<QLabel *>(u"processNotice"_s);
        QVERIFY(notice && notice->text().startsWith(u"App names"_s) && !notice->isHidden());
        window.selectPage(Window::Page::Applications);
        update(About::AppInfo::Old, true, {app, closeRow(u"other"_s, {41002})}, 2000);
        QCOMPARE(window.m_apps->model()->rowCount(), 2);
        QVERIFY(window.m_appsNotice->text().contains(u"out of date"_s));
        update(About::AppInfo::Current, true, {app}, 2000);
        QVERIFY(!window.m_appsNotice->isVisible());
        QVERIFY(notice->isHidden());
    }

    void foreignActions_data()
    {
        QTest::addColumn<QString>("action");
        for (const auto *name : {"escape", "cancel", "dismiss", "clear", "none", "quit", "return", "skipped",
                                 "skipped-gone", "changed", "restarted", "row-gone", "end-task", "again", "late",
                                 "left", "still-open", "all-closed", "all-ended", "name", "parent", "lost", "reset",
                                 "desktop", "desktop-empty", "desktop-unknown", "missing", "incomplete", "old", "ambiguous"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void foreignActions()
    {
        QFETCH(QString, action);
        EndTaskFixture f;
        f.paths.desktops = {u"LXQt"_s};
        const bool desktop = action.startsWith(u"desktop");
        const auto id = desktop ? u"pcmanfm-qt"_s : u"editor"_s;
        auto app = closeRow(id, {41001});
        const auto other = closeRow(u"other"_s, {41003});
        f.process(41001);
        f.process(41003);
        f.app(id, 41001, "Test", "Exec=/usr/bin/test-program\nStartupWMClass=Shared\n");
        f.app(other.id, 41003, "Other", "Exec=/usr/bin/other\nStartupWMClass=Shared\n");
        if (action.startsWith(u"skipped")) {
            app.pids.insert(u"41002"_s);
            if (action == u"skipped")
                f.process(41002);
        }
        const bool empty = QStringList{"quit","return","skipped","skipped-gone","changed","restarted","desktop-empty"}.contains(action);
        TestWindowTasks tasks;
        tasks.list = action == u"old" ? TestWindowTasks::Unavailable : TestWindowTasks::Foreign;
        tasks.includeOwnWindow = action != u"missing";
        tasks.onCreate = [&] {
            tasks.foreign(99, other.id);
            if (empty)
                return;
            const bool unknown = action == u"cancel" || action == u"none" || action == u"desktop-unknown";
            tasks.foreign(1, unknown ? QString() : action == u"ambiguous" ? u"Shared"_s : id);
            if (action == u"incomplete")
                tasks.find(1)->setData(true, TestWindowTasks::Incomplete);
            if (action == u"left")
                tasks.foreign(2, {});
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app, other});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        const auto choices = [&] { return window.findChild<QListWidget *>(u"closeChoices"_s); };
        const auto box = [&] { return window.findChild<QMessageBox *>(); };
        const auto untouched = [&] {
            checkCloseReleased(window, tasks, f);
            QVERIFY(f.sent.isEmpty());
        };
        if (action == u"missing" || action == u"incomplete" || action == u"old" || action == u"desktop-empty") {
            QTRY_VERIFY(box());
            QVERIFY(box()->text().contains(action == u"desktop-empty" ? u"desktop"_s : u"can't see"_s));
            QVERIFY(tasks.closed.isEmpty());
            untouched();
            return;
        }
        if (!empty) {
            QTRY_VERIFY(choices());
            QVERIFY(tasks.closed.isEmpty() && f.sent.isEmpty());
            auto *dialog = choices()->window();
            auto *confirm = dialog->findChild<QPushButton *>(u"closeSelected"_s);
            auto *none = dialog->findChild<QPushButton *>(u"noneOfThese"_s);
            auto *cancel = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel);
            QVERIFY(none && confirm && cancel);
            if (action == u"clear")
                choices()->item(0)->setCheckState(Qt::Unchecked);
            if (action == u"none" || action == u"cancel" || action == u"clear" || action == u"ambiguous"
                || action == u"desktop-unknown") {
                QVERIFY(!confirm->isEnabled());
                QCOMPARE(none->isVisible(), !desktop);
                QTRY_COMPARE(QApplication::focusWidget(), cancel);
                if (action == u"none" || action == u"clear")
                    none->click();
                else {
                    cancel->click();
                    untouched();
                    QVERIFY(!box() && tasks.closed.isEmpty());
                    return;
                }
            } else if (action == u"escape" || action == u"dismiss" || action == u"lost" || action == u"reset"
                       || action == u"row-gone" || action == u"end-task" || action == u"again") {
                if (action == u"escape")
                    QTest::keyClick(dialog, Qt::Key_Escape);
                else if (action == u"dismiss")
                    dialog->close();
                else if (action == u"lost")
                    tasks.remove(getpid());
                else if (action == u"reset")
                    tasks.model->clear();
                else if (action == u"row-gone")
                    publishCloseRows(window, {other});
                else if (action == u"end-task") {
                    window.endApplication(other.id);
                    // The second action holds its own descriptor until the
                    // confirmation is dismissed. Let that worker finish too.
                    QTRY_VERIFY(box());
                    QCOMPARE(box()->windowTitle(), u"End Task"_s);
                    QVERIFY(!choices() || !choices()->isVisible());
                    box()->reject();
                    QTRY_VERIFY(!window.m_endingTask && !box());
                } else {
                    window.closeSelectedApplication();
                    QTRY_COMPARE(tasks.creations, 2);
                    QTRY_VERIFY(choices());
                    choices()->window()->close();
                }
                untouched();
                QVERIFY(tasks.closed.isEmpty());
                return;
            } else {
                if (action == u"name") {
                    tasks.find(1)->setData(other.id, tasks.appId);
                    tasks.find(1)->setData(id, tasks.appId);
                }
                if (action == u"parent")
                    tasks.find(1)->setData(99, TestWindowTasks::ParentHandle);
                confirm->click();
                const bool unchanged = action != u"name" && action != u"parent";
                QCOMPARE(tasks.closed.size(), int(unchanged));
                if (action != u"still-open" && unchanged)
                    tasks.remove(1);
                if (action == u"late")
                    tasks.foreign(5, {}, 0, u"Save?"_s);
                if (action == u"all-ended")
                    QCOMPARE(eventfd_write(f.handles.key(41001), 1), 0);
                if (auto *request = window.m_closes.value(id))
                    window.advanceClose(request);
                if (action != u"all-closed") {
                    untouched();
                    QVERIFY(!box());
                    return;
                }
            }
        }
        QTRY_VERIFY(box());
        auto *cancel = box()->button(QMessageBox::Cancel);
        QVERIFY(box()->testOption(QMessageBox::Option::DontUseNativeDialog));
        QCOMPARE(box()->defaultButton(), cancel);
        QTRY_COMPARE(QApplication::focusWidget(), cancel);
        QPushButton *accept = nullptr;
        for (auto *button : box()->buttons()) {
            if (box()->buttonRole(button) == QMessageBox::DestructiveRole)
                accept = qobject_cast<QPushButton *>(button);
        }
        QVERIFY(accept && accept != cancel);
        QCOMPARE(accept->text(), action == u"skipped" ? u"End Task"_s : u"Ask to Quit"_s);
        if (action == u"none" || action == u"quit")
            QVERIFY(box()->text().contains(u"system tray") && box()->text().contains(u"can't see"));
        if (action == u"changed")
            f.process(41001, {}, {}, u"/usr/bin/true"_s);
        if (action == u"restarted") {
            QCOMPARE(eventfd_write(f.handles.key(41001), 1), 0);
            f.process(41004);
            publishCloseRows(window, {closeRow(id, {41004})});
        }
        if (action == u"quit" || action == u"changed" || action == u"restarted")
            accept->click();
        else
            QTest::keyClick(cancel, action == u"none" ? Qt::Key_Escape : Qt::Key_Return);
        checkCloseReleased(window, tasks, f);
        if (action == u"quit") {
            QCOMPARE(f.sent.size(), 1);
            QCOMPARE(f.sent.first(), std::make_pair(41001, int(SIGTERM)));
        } else {
            QVERIFY(f.sent.isEmpty());
        }
    }

    void foreignClose()
    {
        EndTaskFixture f;
        f.process(41001);
        const auto app = closeRow(u"org.test.Editor"_s, {41001});
        f.app(app.id, 41001, "Editor", "Exec=/usr/bin/editor\nStartupWMClass=Edit\n");
        TestWindowTasks tasks;
        tasks.list = TestWindowTasks::Foreign;
        tasks.onCreate = [&] {
            tasks.foreign(1, u"EDIT"_s, 0, u"Tom & \"Jerry\" <b>Notes</b>"_s);
            tasks.foreign(2, {}, 1);
            tasks.foreign(3, u"unknown"_s, 0, u"A & B \"draft\""_s);
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QListWidget *>(u"closeChoices"_s), 1800);
        auto *choices = window.findChild<QListWidget *>(u"closeChoices"_s);
        QCOMPARE(choices->count(), 3);
        // #665: HTML-escaped tooltips must be wrapped in <qt> so Qt decodes & and quotes.
        for (int i = 0; i < choices->count(); ++i) {
            const auto tip = choices->item(i)->toolTip();
            QVERIFY(Qt::mightBeRichText(tip));
            QTextDocument doc;
            doc.setHtml(tip);
            const auto expected = i == 0 ? u"Tom & \"Jerry\" <b>Notes</b>"_s
                                : i == 1 ? u"Untitled window"_s
                                         : u"A & B \"draft\" (unknown app)"_s;
            QCOMPARE(doc.toPlainText(), expected);
        }
        QCOMPARE(choices->item(0)->checkState(), Qt::Checked);
        QCOMPARE(choices->item(1)->checkState(), Qt::Checked);
        QCOMPARE(choices->item(2)->checkState(), Qt::Unchecked);
        QVERIFY(tasks.closed.isEmpty() && f.sent.isEmpty());
        auto *button = window.findChild<QPushButton *>(u"closeSelected"_s);
        QVERIFY(button && button->isDefault());
        button->click();
        QCOMPARE(tasks.closed, QStringList{u"2"_s});
        tasks.remove(1);
        tasks.foreign(4, u"EDIT"_s, 0, u"<b>Notes</b>"_s);
        checkCloseReleased(window, tasks, f);
        QCOMPARE(tasks.closed, QStringList{u"2"_s});
        QVERIFY(f.sent.isEmpty());
    }

    void commandCloseRecheck()
    {
        EndTaskFixture f;
        f.paths.sessionScope = u"/user.slice/user-%1.slice/session-7.scope"_s.arg(f.paths.uid);
        auto app = closeRow(u"terminal"_s, {41001});
        app.scopes.insert(u"41001"_s, f.paths.sessionScope);
        f.process(41001, f.paths.sessionScope.toUtf8());
        f.source.desktop.apps = std::make_shared<About::AppReader>(f.paths);
        std::atomic_bool moved = false;
        f.source.attributedPids = [&](const QString &, const auto &) {
            return moved.load() ? QSet<QString>{} : app.pids;
        };
        TestWindowTasks tasks;
        tasks.onCreate = [&] {
            tasks.add(app);
            moved = true; // The worker must recheck even after a negative command match.
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(moved.load());
        QTRY_VERIFY_WITH_TIMEOUT(window.m_closes.isEmpty() || !tasks.closed.isEmpty(), 1500);
        QVERIFY(tasks.closed.isEmpty() && f.sent.isEmpty());
    }

    void commandBeforeSignal()
    {
        EndTaskFixture f;
        f.paths.sessionScope = u"/user.slice/user-%1.slice/session-7.scope"_s.arg(f.paths.uid);
        auto app = closeRow(u"script"_s, {41001});
        app.scopes.insert(u"41001"_s, f.paths.sessionScope);
        const auto exe = f.dir.filePath(u"python3.14"_s);
        f.write(u"python3.14"_s, "binary");
        f.process(41001, f.paths.sessionScope.toUtf8(), {}, exe);
        f.command(41001, "python3.14", "python3\0/opt/first\0"_ba, f.paths.uid);
        f.source.desktop.apps = std::make_shared<About::AppReader>(f.paths);
        int checks = 0;
        f.source.attributedPids = [&](const QString &, const auto &) {
            if (++checks == 2)
                f.write(u"proc/41001/cmdline"_s, "python3\0/opt/second\0"_ba);
            return app.pids;
        };
        const auto targets = About::prepareEndTask(app, {}, f.source);
        QCOMPARE(About::endTargetCount(*targets), 1);
        QCOMPARE(About::endTask(*targets).ended, 0);
        QVERIFY(f.sent.isEmpty());
    }

    void closeMissingList_data()
    {
        QTest::addColumn<bool>("otherRows");
        QTest::newRow("empty") << false;
        QTest::newRow("target-but-not-us") << true;
    }

    void closeMissingList()
    {
        QFETCH(bool, otherRows);
        const auto app = closeRow(u"editor"_s, {41001});
        EndTaskFixture fixture;
        fixture.process(41001);
        TestWindowTasks tasks;
        tasks.includeOwnWindow = false;
        QElapsedTimer elapsed;
        tasks.onCreate = [&] {
            if (otherRows)
                tasks.add(app);
            elapsed.start();
        };
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QMessageBox *>(), 1600);
        QVERIFY(elapsed.elapsed() >= 1000);
        auto *message = window.findChild<QMessageBox *>();
        QCOMPARE(message->text(), u"Close Application can't see which windows are open, so nothing was closed.\n"
                                  "Save your work in the app and close it there, or use End Task."_s);
        QCOMPARE(message->defaultButton(), message->button(QMessageBox::Cancel));
        QCOMPARE(message->escapeButton(), message->button(QMessageBox::Cancel));
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(tasks.closed.isEmpty() && fixture.sent.isEmpty());
    }

    void closeLateList_data()
    {
        QTest::addColumn<int>("arrival");
        QTest::newRow("inserted") << 0;
        QTest::newRow("late-pid") << 1;
        QTest::newRow("seen-by-sample") << 2;
        QTest::newRow("already-listed") << 3;
    }

    void closeLateList()
    {
        QFETCH(int, arrival);
        const auto app = closeRow(u"editor"_s, {41001});
        EndTaskFixture fixture;
        fixture.process(41001);
        TestWindowTasks tasks;
        tasks.includeOwnWindow = arrival == 3;
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        QElapsedTimer elapsed;
        tasks.onCreate = [&] {
            elapsed.start();
            if (arrival == 3) {
                tasks.add(app);
                return;
            }
            if (arrival)
                tasks.add(0, QString(About::TaskManagerId));
            QTimer::singleShot(150, Qt::PreciseTimer, tasks.model, [&] {
                if (!arrival) {
                    tasks.add(getpid(), QString(About::TaskManagerId));
                } else {
                    const QSignalBlocker block(arrival == 2 ? tasks.model.data() : nullptr);
                    tasks.find(0)->setData(getpid(), tasks.pid);
                }
                if (arrival != 2) {
                    QVERIFY(window.m_closeSettleTimer);
                    QVERIFY(window.m_closeSettleTimer->remainingTime() <= 100);
                }
                QTimer::singleShot(50, Qt::PreciseTimer, tasks.model, [&] { tasks.add(app); });
            });
        };
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(tasks.model);
        // Send repeated real sample results while settling. A timer restarted
        // on each sample would wait for the one-second cap.
        while (tasks.closed.isEmpty() && elapsed.elapsed() < 650) {
            publishCloseRows(window, {app});
            QTest::qWait(10);
        }
        QCOMPARE(tasks.closed, QStringList{u"41001"_s});
        QVERIFY(elapsed.elapsed() >= (arrival == 3 ? 100 : 300));
        window.cancelClose(app.id);
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(fixture.sent.isEmpty());
    }

    void closeListLost_data()
    {
        QTest::addColumn<int>("when");
        QTest::newRow("target-then-us-then-back") << 0;
        QTest::newRow("windows") << 1;
        QTest::newRow("grace") << 2;
        QTest::newRow("during-close-window") << 3;
        QTest::newRow("silent-between-windows") << 4;
        QTest::newRow("silent-before-deadline") << 5;
        QTest::newRow("reset") << 6;
    }

    void closeListLost()
    {
        QFETCH(int, when);
        const auto app = closeRow(u"editor"_s, {41001});
        EndTaskFixture fixture;
        fixture.process(41001);
        TestWindowTasks tasks;
        const bool withWindow = when != 2 && when != 5;
        tasks.onCreate = [&] {
            if (withWindow)
                tasks.add(app);
            if (when == 3 || when == 4)
                tasks.add(app);
        };
        if (when == 3 || when == 4) {
            tasks.onClose = [&] {
                const QSignalBlocker block(when == 4 ? tasks.model.data() : nullptr);
                tasks.remove(getpid());
            };
        }
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        if (withWindow)
            QTRY_COMPARE(tasks.closed, QStringList{u"41001"_s});
        else
            QTRY_VERIFY(window.m_tasks && !window.m_closeSettleTimer);
        if (when == 0) {
            tasks.remove(41001);
            QVERIFY(!window.m_closes.isEmpty());
            tasks.remove(getpid());
            tasks.add(getpid(), QString(About::TaskManagerId));
        } else if (when == 1 || when == 2) {
            tasks.remove(getpid());
        } else if (when == 5) {
            {
                const QSignalBlocker block(tasks.model);
                tasks.remove(getpid());
            }
            QTRY_VERIFY(window.m_closes.isEmpty());
        } else if (when == 6) {
            tasks.model->clear();
        }
        QVERIFY(window.m_closes.isEmpty());
        const auto messages = window.findChildren<QMessageBox *>();
        QCOMPARE(messages.size(), 1);
        QVERIFY(messages.first()->text().contains(withWindow ? u"no process was ended"_s : u"nothing was closed"_s));
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(fixture.sent.isEmpty());
        QCOMPARE(tasks.closed.size(), int(withWindow));
    }

    void closeFreshList_data()
    {
        QTest::addColumn<bool>("works");
        QTest::newRow("fresh-working") << true;
        QTest::newRow("fresh-missing") << false;
    }

    void closeFreshList()
    {
        QFETCH(bool, works);
        const auto a = closeRow(u"first"_s, {41001});
        const auto b = closeRow(u"second"_s, {41002});
        EndTaskFixture fixture;
        fixture.process(41001);
        fixture.process(41002);
        QSemaphore preparing, resume;
        fixture.source.attributedPids = [&](const QString &id, const auto &) {
            if (id == a.id) {
                preparing.release();
                resume.acquire();
                return a.pids;
            }
            return b.pids;
        };
        const auto join = qScopeGuard([&] {
            resume.release();
            QVERIFY(stepsDone());
        });
        TestWindowTasks tasks;
        tasks.includeOwnWindow = false;
        QElapsedTimer elapsed;
        tasks.onCreate = [&] {
            if (tasks.creations == 2) {
                elapsed.start();
                if (works)
                    tasks.add(getpid(), QString(About::TaskManagerId));
                tasks.add(a);
            }
        };
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {a, b});
        selectCloseRow(window, a.name);
        window.m_closeApplication->trigger();
        QTRY_COMPARE(preparing.available(), 1);
        selectCloseRow(window, b.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        QCOMPARE(window.m_closes.keys(), QStringList{a.id});
        QVERIFY(!window.m_tasks && !window.m_closeSettleTimer);
        QTRY_VERIFY(!tasks.model);
        window.findChild<QMessageBox *>()->reject();
        QTRY_VERIFY(!window.findChild<QMessageBox *>());
        resume.release(10); // Also for the look before the signal.
        QTRY_COMPARE(tasks.creations, 2);
        if (works) {
            QTRY_COMPARE(tasks.closed, QStringList{u"41001"_s});
            QVERIFY(elapsed.elapsed() >= 100 && elapsed.elapsed() < 800);
            // It goes on to the end, with its signal (#770).
            tasks.remove(41001);
            QTRY_VERIFY(window.m_closes.isEmpty());
            QCOMPARE(fixture.sent, (QList<std::pair<int, int>>{{41001, SIGTERM}}));
        } else {
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            QVERIFY(elapsed.elapsed() >= 1000);
            QVERIFY(tasks.closed.isEmpty());
        }
        checkCloseReleased(window, tasks, fixture);
        QCOMPARE(fixture.sent.size(), int(works));
    }

    void closePluginRetry()
    {
        const auto app = closeRow(u"editor"_s, {41001});
        EndTaskFixture fixture;
        fixture.process(41001);
        Window window(fixture.paths);
        window.m_taskPluginPathForTest = fixture.dir.filePath(u"absent.so"_s);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        auto *box = window.findChild<QMessageBox *>();
        QVERIFY(box->text().contains(u"A part of Platinum Task Manager couldn't be loaded."_s));
        QVERIFY(!window.m_taskPlugin && !window.m_tasks && !window.m_closeSettleTimer && window.m_closes.isEmpty());
        box->reject();
        QTRY_VERIFY(!window.findChild<QMessageBox *>());
        window.m_taskPluginPathForTest.clear();
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.m_taskPlugin && window.m_tasks && window.m_closeSettleTimer);
        // The real plugin loads offscreen, where there are no windows.
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        QVERIFY(!window.findChild<QMessageBox *>()->text().contains(u"couldn't be loaded"_s));
        QVERIFY(!window.m_tasks && !window.m_closeSettleTimer && window.m_closes.isEmpty());
        QVERIFY(fixture.sent.isEmpty());
    }

    void closeListButtons_data()
    {
        QTest::addColumn<QString>("action");
        for (const char *action : {"cancel", "return", "escape", "close", "cancel-confirm", "return-confirm", "confirm", "gone",
                                   "selection", "page", "ending", "multiple", "wrong-root", "busy-on-click", "stalled"})
            QTest::newRow(action) << QString::fromLatin1(action);
    }

    void closeListButtons()
    {
        QFETCH(QString, action);
        const auto app = closeRow(u"editor"_s, {41001});
        const auto other = closeRow(u"neighbor"_s, {41002});
        EndTaskFixture fixture;
        fixture.process(41001);
        fixture.process(41002);
        TestWindowTasks tasks;
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app, other});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.m_tasks && !window.m_closeSettleTimer);
        const auto findBox = [&](const QString &title) -> QMessageBox * {
            for (auto *box : window.findChildren<QMessageBox *>()) {
                if (box->windowTitle() == title && box->isVisible())
                    return box;
            }
            return nullptr;
        };
        const auto destructive = [](QMessageBox *box) -> QAbstractButton * {
            for (auto *button : box->buttons()) {
                if (box->buttonRole(button) == QMessageBox::DestructiveRole)
                    return button;
            }
            return nullptr;
        };
        const auto pressReturn = [](QMessageBox *box) {
            // The KDE native helper can show a second box with a different
            // default. Check the actual key recipient as well as the option.
            QVERIFY(box->testOption(QMessageBox::Option::DontUseNativeDialog));
            QTRY_COMPARE(QApplication::activeWindow(), box);
            auto *cancel = box->button(QMessageBox::Cancel);
            QVERIFY(cancel);
            QCOMPARE(box->defaultButton(), cancel);
            QTRY_COMPARE(QApplication::focusWidget(), cancel);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        };
        if (action == u"ending"_s || action == u"multiple"_s) {
            selectCloseRow(window, other.name);
            if (action == u"ending"_s) {
                window.m_endTask->trigger();
                QTRY_VERIFY(findBox(u"End Task"_s));
            } else {
                window.m_closeApplication->trigger();
                QVERIFY(stepsDone());
                QCoreApplication::sendPostedEvents(nullptr, QEvent::FutureCallOut);
                QCOMPARE(window.m_closes.size(), 2);
            }
        }
        tasks.remove(getpid());
        auto *box = findBox(u"Close Application"_s);
        QVERIFY(box);
        QCOMPARE(window.findChildren<QMessageBox *>().size(), action == u"ending"_s ? 2 : 1);
        QVERIFY(window.m_closes.isEmpty() && !window.m_tasks && !window.m_closeSettleTimer);
        QVERIFY(fixture.sent.isEmpty() && tasks.closed.isEmpty());
        if (action == u"multiple"_s || action == u"ending"_s) {
            QCOMPARE(box->standardButtons(), QMessageBox::Ok);
            QCOMPARE(box->buttons().size(), 1);
            box->accept();
            if (action == u"ending"_s) {
                QVERIFY(window.m_endingTask);
                findBox(u"End Task"_s)->reject();
            }
        } else if (action == u"cancel"_s) {
            box->button(QMessageBox::Cancel)->click();
        } else if (action == u"return"_s) {
            pressReturn(box);
        } else if (action == u"escape"_s) {
            QTest::keyClick(box, Qt::Key_Escape);
        } else if (action == u"close"_s) {
            box->close();
        } else {
            QVERIFY(destructive(box));
            QCOMPARE(destructive(box)->text(), u"End Task"_s);
            if (action == u"gone"_s) {
                publishCloseRows(window, {other});
                selectCloseRow(window, other.name);
            } else if (action == u"selection"_s) {
                // The ID survives but the process and display name change.
                fixture.process(41003);
                auto current = closeRow(app.id, {41003});
                current.name = u"New editor"_s;
                publishCloseRows(window, {other, current});
                selectCloseRow(window, other.name);
            } else if (action == u"page"_s) {
                window.selectPage(Window::Page::Cpu);
            } else if (action == u"wrong-root"_s) {
                auto wrong = std::make_shared<About::EndTaskSource>(fixture.source);
                wrong->procRoot.clear();
                window.m_endTaskSource = wrong;
            } else if (action == u"busy-on-click"_s) {
                window.m_endingTask = true;
            } else if (action == u"stalled"_s) {
                window.showAppInfo({About::AppInfo::Stalled, {}});
            }
            destructive(box)->click();
            if (action == u"busy-on-click"_s) {
                QVERIFY(window.m_endingTask);
                window.m_endingTask = false;
            } else if (action == u"stalled"_s) { // The button says why it does nothing.
                auto *message = findBox(u"End Task"_s);
                QVERIFY(message && message->text().contains(u"can't be verified right now"));
                message->accept();
            } else if (action != u"gone"_s && action != u"wrong-root"_s) {
                QTRY_VERIFY(findBox(u"End Task"_s));
                auto *confirm = findBox(u"End Task"_s);
                const auto name = action == u"selection"_s ? u"New editor"_s : app.name;
                QVERIFY(confirm->text().startsWith(u"End %1?"_s.arg(name)));
                QVERIFY(confirm->text().contains(u"Unsaved work may be lost."_s));
                QVERIFY(fixture.sent.isEmpty());
                if (action == u"confirm"_s || action == u"selection"_s) {
                    QVERIFY(destructive(confirm));
                    destructive(confirm)->click();
                    QTRY_VERIFY(!window.m_endingTask);
                } else if (action == u"return-confirm"_s) {
                    pressReturn(confirm);
                } else {
                    confirm->button(QMessageBox::Cancel)->click();
                }
            }
        }
        QVERIFY(!window.m_endingTask);
        QTRY_VERIFY(!window.findChild<QMessageBox *>());
        checkCloseReleased(window, tasks, fixture);
        const int killed = action == u"confirm"_s ? 41001 : action == u"selection"_s ? 41003 : 0;
        QCOMPARE(fixture.sent, (killed ? QList<std::pair<int, int>>{{killed, SIGKILL}}
                                      : QList<std::pair<int, int>>{}));
        QVERIFY(tasks.closed.isEmpty());
    }

    void closeDesktopFiles_data()
    {
        QTest::addColumn<QString>("scenario");
        for (const auto *name : {"files", "empty", "updated", "hidden", "other-command", "unverified", "plasma"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void closeDesktopFiles()
    {
        QFETCH(QString, scenario);
        EndTaskFixture f;
        f.paths.desktops = scenario == u"plasma" ? QStringList{"KDE"} : QStringList{"LXQt", "kwin_wayland"};
        const auto scope = u"/user.slice/user-%1.slice/session-7.scope"_s.arg(f.paths.uid);
        auto app = closeRow(u"pcmanfm-qt"_s, {41001, 41002});
        app.controlExecutables.clear();
        for (const int pid : {41001, 41002}) {
            app.scopes.insert(QString::number(pid), scope);
            const auto program = scenario == u"updated" ? u"pcmanfm-qt (deleted)"_s : u"pcmanfm-qt"_s;
            f.write(program, "fixture");
            f.process(pid, scope.toUtf8(), {}, f.dir.filePath(program));
            f.command(pid, "pcmanfm-qt", scenario == u"other-command" ? QByteArray(5000, 'x') : "pcmanfm-qt /tmp", f.paths.uid);
        }
        if (scenario == u"hidden") {
            f.lock(41001);
            f.command(41001, "pcmanfm-qt", "pcmanfm-qt", f.paths.uid);
        }
        TestWindowTasks tasks;
        tasks.onCreate = [&] {
            if (scenario == u"files")
                tasks.add(41001, app.id);
            if (scenario == u"unverified")
                tasks.add(41999, app.id);
        };
        Window window(f.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(f.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        if (scenario == u"files") {
            QTRY_COMPARE(tasks.closed, QStringList{"41001"});
            tasks.remove(41001);
        }
        if (scenario != u"plasma")
            QTRY_VERIFY_WITH_TIMEOUT(window.m_closes.isEmpty(), 1400);
        checkCloseReleased(window, tasks, f);
        auto *message = window.findChild<QMessageBox *>();
        if (scenario == u"plasma") {
            QVERIFY(!message);
            QCOMPARE(f.sent.size(), 2);
            for (const auto &sent : f.sent)
                QCOMPARE(sent.second, SIGTERM);
            return;
        }
        QVERIFY(f.sent.isEmpty());
        if (scenario == u"files") {
            QVERIFY(!message);
        } else {
            QVERIFY(tasks.closed.isEmpty());
            QVERIFY(message);
            QCOMPARE(message->standardButtons(), QMessageBox::Ok);
            if (scenario == u"unverified")
                QVERIFY(message->text().contains(u"could not be verified"));
            else
                QCOMPARE(message->text(), u"PCManFM-Qt has no open windows. It keeps running because it also draws the desktop."_s);
        }
        const auto targets = About::prepareEndTask(app, {}, f.source);
        QCOMPARE(About::endTask(*targets).ended, 2);
        for (const auto &sent : f.sent)
            QCOMPARE(sent.second, SIGKILL);
    }

    void sessionTargets_data()
    {
        QTest::addColumn<QString>("scenario");
        for (const auto *name : {"konsole", "kwi", "foreign", "hidden-other", "tab", "gone", "no-mount",
                                 "changed-unit", "lost-parent", "moved", "duplicate", "duplicate-apps"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void sessionTargets()
    {
        QFETCH(QString, scenario);
        EndTaskFixture f;
        const auto base = u"/user.slice/user-%1.slice/"_s.arg(f.paths.uid);
        const auto slice = base + u"user@%1.service/app.slice/"_s.arg(f.paths.uid);
        const auto session = base + u"session-7.scope"_s;
        f.paths.sessionScope = session;
        const auto app = scenario == u"kwi" ? u"kwi"_s : u"konsole"_s;
        const auto unit = slice + u"app-"_s + app + u"-100.scope"_s;
        const auto tab = slice + u"vte-spawn-01234567-1234-1234-1234-123456789abc.scope"_s;
        const auto program = [&](const QString &name) {
            f.write(u"bin/"_s + name, "program");
            return f.dir.filePath(u"bin/"_s + name);
        };
        for (const auto &name : {app, u"vault"_s})
            f.write(u"usr/share/applications/"_s + name + u".desktop"_s, "[Desktop Entry]\nType=Application\nName="
                    + name.toUtf8() + "\nExec=" + program(name).toUtf8() + '\n');
        const auto mount = [&](const QString &pid) {
            const auto dir = f.dir.filePath(u"proc/%1/ns"_s.arg(pid));
            QVERIFY(QDir().mkpath(dir));
            QCOMPARE(::symlink("mnt:[1]", QFile::encodeName(dir + u"/mnt"_s).constData()), 0);
        };
        mount(u"self"_s);
        const auto members = [&](const QString &scope, const QByteArray &ids) {
            f.write(u"sys/fs/cgroup"_s + scope + u"/cgroup.procs"_s, ids);
        };
        const auto add = [&](int pid, int parent, const QString &name, const QString &where) {
            const auto path = program(name);
            f.process(pid, where.toUtf8(), {}, path);
            f.command(pid, name.toUtf8(), path.toUtf8() + '\0', f.paths.uid, parent);
            mount(QString::number(pid));
            members(where, QByteArray::number(pid) + '\n');
        };
        members(unit, {});
        add(100, 1, app, app == u"kwi" ? session : unit + u"/main.scope"_s);
        int parent = 100;
        if (scenario == u"tab") {
            add(99, 100, u"bash"_s, tab);
            parent = 99;
        }
        add(101, parent, u"fish"_s, app == u"kwi" ? unit : session);
        if (scenario.startsWith(u"duplicate"))
            members(scenario == u"duplicate" ? session : slice + u"app-unknown-1.scope"_s, "100\n101\n");
        About::MemoryCollector collector(f.paths);
        f.source.attributedPids = [&](const auto &id, const auto &scopes) { return collector.scopedControlPids(id, scopes); };
        const auto apps = collector.read(u"System"_s).apps;
        const auto row = std::ranges::find(apps, app, &About::AppMemory::id);
        if (scenario.startsWith(u"duplicate")) {
            for (const auto &entry : apps) {
                QVERIFY(!entry.pids.contains(u"100"_s));
                QCOMPARE(About::endTargetCount(*About::prepareEndTask(entry, {}, f.source)), 0);
            }
            return;
        }
        QVERIFY(row != apps.end());
        QVERIFY(row->pids.contains(u"101"_s));
        const auto reset = qScopeGuard([] { otherOwner.clear(); });
        if (scenario == u"foreign")
            otherOwner = QFile::encodeName(f.dir.filePath(u"proc/100"_s));
        if (scenario == u"hidden-other") {
            f.lock(100);
            f.write(u"proc/100/comm"_s, "vault\n");
        }
        if (scenario == u"gone")
            QVERIFY(QFile::remove(f.dir.filePath(u"proc/100/stat"_s)));
        if (scenario == u"no-mount")
            QVERIFY(QFile::remove(f.dir.filePath(u"proc/100/ns/mnt"_s)));
        if (scenario == u"changed-unit")
            f.write(u"proc/100/cgroup"_s, "0::/other\n");
        auto selection = *row;
        const bool split = scenario == u"konsole" || scenario == u"kwi";
        if (!split)
            selection.pids = {u"101"_s}; // The outside process isn't itself a target.
        const auto targets = About::prepareEndTask(selection, {}, f.source);
        const bool later = scenario == u"lost-parent" || scenario == u"moved";
        QCOMPARE(About::endTargetCount(*targets), split ? 2 : int(later));
        if (scenario == u"lost-parent")
            f.command(101, "fish", "fish", f.paths.uid, 1);
        if (scenario == u"moved")
            f.write(u"proc/101/cgroup"_s, "0::" + base.toUtf8() + "session-8.scope\n");
        for (const int signal : {SIGTERM, SIGKILL}) {
            f.sent.clear();
            QCOMPARE(About::signalTargets(*targets, signal).ended, split ? 2 : 0);
            QSet<int> actual;
            for (const auto &[pid, number] : f.sent) {
                QCOMPARE(number, signal);
                actual.insert(pid);
            }
            QCOMPARE(actual, (split ? QSet<int>{100, 101} : QSet<int>{}));
        }
    }

    void closeSequence_data()
    {
        QTest::addColumn<int>("scenario");
        QTest::newRow("window-closes") << 0;
        QTest::newRow("exits-in-grace") << 1;
        QTest::newRow("window-stays-open") << 2;
        QTest::newRow("windowless") << 3;
        QTest::newRow("empty-then-fills") << 4;
        QTest::newRow("unclosable-window") << 5;
        QTest::newRow("new-window-during-window-wait") << 6;
    }

    void closeSequence()
    {
        QFETCH(int, scenario);
        constexpr int parent = 41003, child = 41002, outsider = 41001;
        const auto app = closeRow(u"editor"_s, {parent, child});
        EndTaskFixture fixture;
        fixture.process(parent);
        fixture.process(child);
        fixture.write(u"proc/41003/stat"_s, "41003 (some ) name) S 1 0 0\n");
        fixture.write(u"proc/41002/stat"_s, "41002 (child) S 41003 0 0\n");
        TestWindowTasks tasks;
        tasks.onCreate = [&] {
            // Never asked to close, even with the app's ID. That one keeps the
            // app from getting a signal, see closeWindowOfNewProcess().
            tasks.add(outsider, scenario == 0 || scenario == 1 || scenario == 3 ? u"outsider"_s : app.id);
            if (scenario == 4) {
                QTimer::singleShot(25, tasks.model, [&] { tasks.add(parent, u"other-id"_s); });
            } else if (scenario != 3) {
                tasks.add(parent, u"other-id"_s, scenario != 5);
                if (scenario == 0)
                    tasks.add(child, u"another-id"_s);
            }
        };
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        QCOMPARE(tasks.creations, 0);
        QElapsedTimer elapsed;
        elapsed.start();
        window.m_closeApplication->trigger();
        if (scenario == 0 || scenario == 1 || scenario == 2 || scenario == 4 || scenario == 6) {
            QStringList expected{QString::number(parent)};
            if (scenario == 0)
                expected.append(QString::number(child));
            QTRY_COMPARE_WITH_TIMEOUT(tasks.closed, expected, 1200);
            QVERIFY(fixture.sent.isEmpty());
        }
        if (scenario == 0 || scenario == 1) {
            tasks.remove(parent);
            if (scenario == 0)
                tasks.remove(child);
            elapsed.restart();
            if (scenario == 1) {
                // Make the fake pidfds readable just like exited processes.
                const uint64_t exited = 1;
                for (int fd : fixture.handles.keys())
                    QCOMPARE(write(fd, &exited, sizeof(exited)), ssize_t(sizeof(exited)));
            }
        } else if (scenario == 6) {
            tasks.add(child, u"new-id"_s);
            QVERIFY(window.m_closes.isEmpty());
        }
        checkCloseReleased(window, tasks, fixture);
        if (scenario == 0 || scenario == 3) {
            QVERIFY(elapsed.elapsed() >= (scenario == 3 ? 2100 : 2000));
            QCOMPARE(fixture.sent, (QList<std::pair<int, int>>{{parent, SIGTERM}, {child, SIGTERM}}));
        } else {
            QVERIFY(fixture.sent.isEmpty());
            if (scenario == 2 || scenario == 4 || scenario == 5)
                QVERIFY(elapsed.elapsed() >= 3100);
        }
    }

    void closeSettleCap()
    {
        constexpr int pid = 41001;
        const auto app = closeRow(u"editor"_s, {pid});
        EndTaskFixture fixture;
        fixture.process(pid);
        TestWindowTasks tasks;
        QElapsedTimer elapsed;
        QTimer churn;
        churn.setInterval(25);
        connect(&churn, &QTimer::timeout, &churn, [&] {
            if (!tasks.find(41002))
                tasks.add(41002, u"unrelated"_s);
            else
                tasks.remove(41002);
        });
        tasks.onCreate = [&] {
            tasks.add(app);
            elapsed.start();
            churn.start();
        };
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(tasks.closed.size(), 1, 1600);
        QVERIFY(elapsed.elapsed() >= 1000);
        churn.stop();
        window.cancelClose(app.id);
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(fixture.sent.isEmpty());
    }

    void closeCancellation_data()
    {
        QTest::addColumn<int>("scenario");
        QTest::newRow("window-appears-in-grace") << 0;
        QTest::newRow("end-task-cancels-close") << 1;
        QTest::newRow("restart-same-app") << 2;
        QTest::newRow("row-page-hide-minimize") << 3;
        QTest::newRow("two-apps-share-model") << 4;
        QTest::newRow("minimized") << 5;
    }

    void closeCancellation()
    {
        QFETCH(int, scenario);
        constexpr int pid = 41001, neighbor = 41002;
        const auto app = closeRow(u"editor"_s, {pid});
        const auto other = closeRow(u"neighbor"_s, {neighbor});
        EndTaskFixture fixture;
        fixture.process(pid);
        fixture.process(neighbor);
        TestWindowTasks tasks;
        Window window(fixture.paths);
        stopWhenHidden(window);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app, other});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.m_tasks && !window.m_closeSettleTimer);
        switch (scenario) {
        case 0:
            tasks.add(pid, u"new-window"_s);
            QVERIFY(window.m_closes.isEmpty());
            break;
        case 1: {
            window.m_endTask->trigger();
            QVERIFY(window.m_closes.isEmpty());
            QTRY_VERIFY(window.findChild<QMessageBox *>());
            window.findChild<QMessageBox *>()->button(QMessageBox::Cancel)->click();
            QVERIFY(!window.m_endingTask);
            QTRY_VERIFY(!window.findChild<QMessageBox *>());
            break;
        }
        case 2: {
            const QPointer firstModel = tasks.model;
            window.m_closeApplication->trigger();
            QTRY_VERIFY(!firstModel && tasks.creations == 2 && window.m_closeSettleTimer);
            QElapsedTimer sinceRestart;
            sinceRestart.start();
            checkCloseReleased(window, tasks, fixture);
            QVERIFY(sinceRestart.elapsed() >= 2000);
            break;
        }
        case 3:
            selectCloseRow(window, other.name);
            window.selectPage(Window::Page::Cpu);
            window.showMinimized();
            QCOMPARE(window.m_closes.size(), 1);
            window.hide();
            tasks.remove(getpid()); // Wayland unmaps a hidden window.
            QVERIFY(window.m_closes.isEmpty());
            QVERIFY(window.findChild<QMessageBox *>());
            break;
        case 5:
            window.showMinimized();
            QCOMPARE(window.m_closes.size(), 1);
            break;
        case 4:
            selectCloseRow(window, other.name);
            window.m_closeApplication->trigger();
            QCOMPARE(window.m_closes.size(), 2);
            tasks.add(pid, u"first-app-window"_s);
            QCOMPARE(window.m_closes.size(), 1);
            QCOMPARE(tasks.creations, 1);
            QVERIFY(window.m_tasks);
            break;
        }
        checkCloseReleased(window, tasks, fixture);
        const int expected = scenario == 2 || scenario == 5 ? pid : scenario == 4 ? neighbor : 0;
        QCOMPARE(fixture.sent, (expected ? QList<std::pair<int, int>>{{expected, SIGTERM}}
                                         : QList<std::pair<int, int>>{}));
    }

    void closeQuitWhileWaiting_data()
    {
        QTest::addColumn<bool>("duringCreation");
        QTest::newRow("creating") << true;
        QTest::newRow("waiting") << false;
    }

    void closeQuitWhileWaiting()
    {
        QFETCH(bool, duringCreation);
        const auto app = closeRow(u"editor"_s, {41001});
        EndTaskFixture fixture;
        fixture.process(41001);
        TestWindowTasks tasks;
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        if (duringCreation)
            tasks.onCreate = [&] { window.quit(); };
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        if (!duringCreation) {
            QTRY_VERIFY(window.m_tasks && !window.m_closeSettleTimer);
            window.quit();
            tasks.remove(getpid());
        }
        QTRY_VERIFY(window.isHidden());
        QVERIFY(window.m_closes.isEmpty() && !window.m_tasks && !window.m_closeSettleTimer);
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(!window.findChild<QMessageBox *>());
        QVERIFY(tasks.closed.isEmpty() && fixture.sent.isEmpty());
    }

    void closeTeardown_data()
    {
        QTest::addColumn<int>("stage");
        QTest::newRow("preparation") << 0;
        QTest::newRow("settle") << 1;
        QTest::newRow("window-wait") << 2;
        QTest::newRow("grace") << 3;
        QTest::newRow("worker-recheck") << 4;
        QTest::newRow("window-during-worker-recheck") << 5;
        QTest::newRow("list-lost-during-worker-recheck") << 6;
        QTest::newRow("list-lost-during-worker-and-windows") << 7;
    }

    void closeTeardown()
    {
        QFETCH(int, stage);
        constexpr int pid = 41001;
        auto app = closeRow(u"editor"_s, {pid});
        const auto key = QString::number(pid);
        app.scopes[key] = u"/test.scope"_s;
        EndTaskFixture fixture;
        fixture.process(pid, "/test.scope");
        QSemaphore entered, proceed;
        int checks = 0;
        fixture.source.attributedPids = [&](const QString &id, const auto &) {
            if (id == u"neighbor"_s)
                return QSet<QString>{u"41002"_s};
            if (++checks == (stage == 0 ? 1 : stage >= 4 ? 2 : 0)) {
                entered.release();
                proceed.acquire();
            }
            return app.pids;
        };
        // Release even if an assertion fails while the worker is parked.
        const auto join = qScopeGuard([&] {
            proceed.release();
            QVERIFY(stepsDone());
        });
        TestWindowTasks tasks;
        if (stage == 2)
            tasks.onCreate = [&] { tasks.add(app); };
        auto window = std::make_unique<Window>(fixture.paths);
        window->m_taskPlugin = &tasks;
        window->m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(*window, {app});
        selectCloseRow(*window, app.name);
        window->m_closeApplication->trigger();
        if (stage == 0 || stage >= 4)
            QTRY_COMPARE(entered.available(), 1);
        else if (stage == 1)
            QTRY_VERIFY(window->m_closeSettleTimer);
        else if (stage == 2)
            QTRY_COMPARE(tasks.closed.size(), 1);
        else
            QTRY_VERIFY(window->m_tasks && !window->m_closeSettleTimer);
        if (stage >= 6) {
            if (stage == 7) {
                const auto other = closeRow(u"neighbor"_s, {41002});
                fixture.process(41002);
                tasks.add(other);
                publishCloseRows(*window, {app, other});
                selectCloseRow(*window, other.name);
                window->m_closeApplication->trigger();
                QTRY_COMPARE(tasks.closed, QStringList{u"41002"_s});
            }
            tasks.remove(getpid());
            QVERIFY(window->m_closes.isEmpty());
            QVERIFY(!window->m_tasks && !window->m_closeSignals && !window->m_closeSettleTimer);
            const auto messages = window->findChildren<QMessageBox *>();
            QCOMPARE(messages.size(), 1);
            QCOMPARE(messages.first()->text(),
                     u"Close Application stopped because it can no longer see which windows are open."_s);
            if (stage == 7)
                QCOMPARE(messages.first()->standardButtons(), QMessageBox::Ok);
            else
                QVERIFY(tasks.closed.isEmpty());
        } else if (stage == 5) {
            tasks.add(app);
            QVERIFY(window->m_closes.isEmpty());
        } else {
            window.reset();
        }
        proceed.release();
        QVERIFY(stepsDone());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!tasks.model);
        QVERIFY(fixture.sent.isEmpty());
        for (int fd : fixture.handles.keys())
            QCOMPARE(fcntl(fd, F_GETFD), -1);
    }

    void closeZeroTargets()
    {
        constexpr int pid = 41001;
        const auto app = closeRow(u"editor"_s, {pid, pid + 1});
        EndTaskFixture fixture;
        fixture.process(pid, {}, QByteArrayLiteral("DISPLAY=:ptm-other-session\0"));
        TestWindowTasks tasks;
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        const auto *message = window.findChild<QMessageBox *>();
        QCOMPARE(message->windowTitle(), u"Close Application"_s);
        QCOMPARE(message->text(), u"No running processes for editor could be verified in this session.\n"
                                  u"1 skipped for identity, 1 for session."_s);
        checkCloseReleased(window, tasks, fixture);
        QCOMPARE(tasks.creations, 0);
        QVERIFY(fixture.sent.isEmpty());
    }

    void closeUnverifiedWindow_data()
    {
        QTest::addColumn<bool>("helperWindow");
        QTest::addColumn<int>("opens"); // Milliseconds after the start, 0 for already open.
        QTest::newRow("only-unverified") << false << 0;
        QTest::newRow("both") << true << 0;
        // It goes a moment after the other one, as when the app quits.
        QTest::newRow("both-close") << true << 0;
        QTest::newRow("both-close-at-once") << true << 0;
        // It can open and close again between two deadlines.
        QTest::newRow("brief-in-grace") << false << 650;
        QTest::newRow("brief-while-closing") << true << 650;
    }

    // The process with the window can't be verified, but its helper can. Without
    // asking the window first, nothing may get a signal.
    void closeUnverifiedWindow()
    {
        QFETCH(bool, helperWindow);
        QFETCH(int, opens);
        constexpr int main = 41003, helper = 41002;
        const auto app = closeRow(u"editor"_s, {main, helper});
        EndTaskFixture fixture;
        fixture.process(main, {}, QByteArrayLiteral("DISPLAY=:ptm-other-session\0"));
        fixture.process(helper);
        fixture.write(u"proc/41003/stat"_s, "41003 (editor) S 1 0 0\n");
        fixture.write(u"proc/41002/stat"_s, "41002 (helper) S 41003 0 0\n");
        TestWindowTasks tasks;
        bool opened = false;
        tasks.onCreate = [&] {
            if (helperWindow)
                tasks.add(helper, app.id);
            if (!opens) {
                tasks.add(main, app.id);
                return;
            }
            QTimer::singleShot(opens, tasks.model, [&] {
                tasks.add(main, app.id);
                tasks.remove(main);
                opened = true;
            });
        };
        const auto tag = QByteArrayView(QTest::currentDataTag());
        if (tag == "both-close-at-once")
            tasks.onClose = [&] { tasks.remove(helper); };
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        if (helperWindow) {
            QTRY_COMPARE(tasks.closed.size(), 1);
            if (opens)
                QTRY_VERIFY(opened);
            if (tasks.model && !tasks.onClose)
                tasks.remove(helper);
            if (tag.startsWith("both-close")) {
                QTest::qWait(100);
                QVERIFY(tasks.model && !window.m_closes.isEmpty());
                tasks.remove(main);
                checkCloseReleased(window, tasks, fixture);
                QCOMPARE(fixture.sent, (QList<std::pair<int, int>>{{helper, SIGTERM}}));
                return;
            }
        } else if (opens) {
            QTRY_VERIFY(opened);
        }
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(fixture.sent.isEmpty());
        QCOMPARE(tasks.closed, helperWindow ? QStringList{QString::number(helper)} : QStringList{});
        // Say why nothing seems to happen, but not if a window did something.
        const auto *message = window.findChild<QMessageBox *>();
        QCOMPARE(bool(message), !helperWindow && !opens);
        if (message)
            QVERIFY(message->text().startsWith(u"editor is still open."_s));
    }

    void closeWindowOfNewProcess_data()
    {
        QTest::addColumn<QString>("windowApp");
        QTest::addColumn<bool>("inRow"); // The next sample puts the process into the row.
        QTest::addColumn<int>("opens"); // Milliseconds after the start, 0 for already open.
        QTest::addColumn<bool>("brief");
        QTest::newRow("sampled") << u"other"_s << true << 0 << false;
        QTest::newRow("sampled-later") << u"other"_s << true << 650 << false;
        QTest::newRow("sampled-brief") << u"other"_s << true << 650 << true;
        // The sample comes while the window is open. Nothing else changes then.
        QTest::newRow("sampled-between") << u"other"_s << true << 650 << true;
        // The window names the app, whatever its process is.
        QTest::newRow("named") << u"editor"_s << false << 0 << false;
        QTest::newRow("named-brief") << u"Editor"_s << false << 650 << true;
        // A window can get its name after it opened.
        QTest::newRow("named-later") << u"editor"_s << false << -650 << false;
        QTest::newRow("named-later-brief") << u"editor"_s << false << -650 << true;
        // A process can leave the row while its window is open.
        QTest::newRow("left-row") << u"other"_s << false << 0 << false;
        QTest::newRow("unrelated") << u"other"_s << false << 0 << false;
    }

    // The app can open a window from a process that wasn't in the row when Close
    // started. While it's open, nothing may get a signal.
    void closeWindowOfNewProcess()
    {
        QFETCH(QString, windowApp);
        QFETCH(bool, inRow);
        QFETCH(int, opens);
        QFETCH(bool, brief);
        constexpr int helper = 41002, late = 41004;
        const bool leaves = qstrcmp(QTest::currentDataTag(), "left-row") == 0;
        const auto app = closeRow(u"editor"_s, {helper}), both = closeRow(u"editor"_s, {helper, late});
        EndTaskFixture fixture;
        fixture.process(helper);
        fixture.write(u"proc/41002/stat"_s, "41002 (helper) S 1 0 0\n");
        TestWindowTasks tasks;
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        bool opened = false;
        const auto open = [&] {
            if (qstrcmp(QTest::currentDataTag(), "sampled-between") == 0) {
                tasks.add(late, windowApp);
                QTimer::singleShot(200, tasks.model, [&] {
                    publishCloseRows(window, {both});
                    if (tasks.model)
                        tasks.remove(late);
                    opened = true;
                });
                return;
            }
            if (inRow || leaves)
                publishCloseRows(window, {leaves ? app : both});
            if (opens < 0)
                tasks.find(late)->setData(windowApp, tasks.appId);
            else
                tasks.add(late, windowApp);
            if (brief)
                tasks.remove(late);
            opened = true;
        };
        tasks.onCreate = [&] {
            if (opens < 0)
                tasks.add(late, {});
            if (opens)
                QTimer::singleShot(std::abs(opens), tasks.model, open);
            else
                open();
        };
        publishCloseRows(window, {leaves ? both : app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(opened);
        checkCloseReleased(window, tasks, fixture);
        QCOMPARE(fixture.sent.isEmpty(), windowApp != u"other"_s || inRow || leaves);
        QVERIFY(tasks.closed.isEmpty());
    }

    void closeOwnRow_data()
    {
        QTest::addColumn<bool>("sibling");
        QTest::addColumn<bool>("listed");
        QTest::newRow("self-only") << false << false;
        QTest::newRow("sibling-window") << true << true;
        QTest::newRow("sibling-no-list") << true << false;
    }

    void closeOwnRow()
    {
        QFETCH(bool, sibling);
        QFETCH(bool, listed);
        constexpr int other = 41001;
        const int self = getpid();
        auto app = sibling ? closeRow(QString(About::TaskManagerId), {self, other})
                           : closeRow(QString(About::TaskManagerId), {self});
        EndTaskFixture fixture;
        fixture.process(self);
        fixture.process(other);
        TestWindowTasks tasks;
        tasks.includeOwnWindow = listed;
        tasks.onCreate = [&] {
            tasks.add(other, u"sibling-id"_s);
        };
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        int quit = 0;
        window.m_quitForTest = [&] {
            ++quit;
            QCOMPARE(tasks.closed, sibling && listed ? QStringList{QString::number(other)} : QStringList{});
            window.close();
        };
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QCOMPARE(quit, sibling ? 0 : 1);
        QTRY_COMPARE(quit, 1);
        QCOMPARE(tasks.creations, sibling ? 1 : 0);
        QVERIFY(!window.findChild<QMessageBox *>());
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(fixture.sent.isEmpty());
        QVERIFY(window.isHidden());
    }

    void closeRechecksIdentity_data()
    {
        QTest::addColumn<bool>("swap");
        QTest::newRow("executable-swap") << true;
        QTest::newRow("pid-reused") << false;
    }

    void closeRechecksIdentity()
    {
        QFETCH(bool, swap);
        constexpr int pid = 41001;
        // Even if a stale row lists this process, Close must never include it.
        const auto app = closeRow(u"editor"_s, {pid, getpid()});
        EndTaskFixture fixture;
        fixture.process(pid);
        fixture.process(getpid());
        TestWindowTasks tasks;
        Window window(fixture.paths);
        window.m_taskPlugin = &tasks;
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        int quit = 0;
        window.m_quitForTest = [&] { ++quit; };
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_closeApplication->trigger();
        QTRY_VERIFY(window.m_tasks && !window.m_closeSettleTimer);
        if (swap) {
            fixture.process(pid, {}, {}, u"/usr/bin/true"_s);
        } else {
            const uint64_t exited = 1;
            QCOMPARE(fixture.handles.size(), 1);
            QCOMPARE(write(fixture.handles.key(pid), &exited, sizeof(exited)), ssize_t(sizeof(exited)));
            fixture.process(pid);
        }
        checkCloseReleased(window, tasks, fixture);
        QVERIFY(tasks.closed.isEmpty());
        QVERIFY(fixture.sent.isEmpty());
        QCOMPARE(quit, 0);
    }

    void closeSignalsTestChildren()
    {
        QProcess handlesTerm, defaultTerm, otherSession, otherScope;
        const auto cleanup = qScopeGuard([&] {
            for (auto *child : {&handlesTerm, &defaultTerm, &otherSession, &otherScope}) {
                if (child->state() != QProcess::NotRunning) {
                    child->kill();
                    child->waitForFinished();
                }
            }
        });
        auto env = QProcessEnvironment::systemEnvironment();
        env.remove(u"WAYLAND_DISPLAY"_s);
        env.insert(u"DISPLAY"_s, u":72"_s);
        handlesTerm.setProcessEnvironment(env);
        handlesTerm.start(u"/usr/bin/bash"_s, {u"-c"_s, u"trap 'exit 42' TERM; echo ready; read -r forever"_s});
        QVERIFY(handlesTerm.waitForStarted());
        QVERIFY(handlesTerm.waitForReadyRead());
        QCOMPARE(handlesTerm.readLine(), "ready\n");
        const auto sleep = QStandardPaths::findExecutable(u"sleep"_s);
        QVERIFY(!sleep.isEmpty());
        QVERIFY(startEndTaskChild(defaultTerm, sleep, ":72"));
        QVERIFY(startEndTaskChild(otherSession, sleep, ":73"));
        QVERIFY(startEndTaskChild(otherScope, sleep, ":72"));
        QFile cgroup(u"/proc/self/cgroup"_s);
        QVERIFY(cgroup.open(QIODevice::ReadOnly));
        QString scope;
        for (const auto &line : cgroup.readAll().split('\n'))
            if (line.startsWith("0::"))
                scope = QString::fromUtf8(line.mid(3));
        if (scope.isEmpty())
            QSKIP("Requires a unified cgroup hierarchy");

        const auto appPids = {int(handlesTerm.processId()), int(defaultTerm.processId()),
                              int(otherSession.processId()), int(otherScope.processId())};
        auto app = closeRow(u"test-owned-children"_s, appPids);
        for (const auto &pid : app.pids)
            app.scopes[pid] = scope;
        app.scopes[QString::number(otherScope.processId())] = scope + u"-other"_s;
        auto source = About::systemEndTaskSource(About::systemPaths());
        source.attributedPids = [&](const QString &, const auto &) { return app.pids; };
        int sends = 0;
        const auto send = source.sendSignal;
        source.sendSignal = [&](int fd, int signal) {
            ++sends;
            return send(fd, signal);
        };
        const auto prepared = About::prepareEndTask(app, {{}, ":72"}, source);
        QCOMPARE(About::endTargetCount(*prepared), 2);
        QCOMPARE(About::endTargetSkips(*prepared).session, 1);
        QCOMPARE(About::endTargetSkips(*prepared).identity, 1);
        QCOMPARE(About::signalTargets(*prepared, SIGTERM).ended, 2);
        QTRY_COMPARE(handlesTerm.state(), QProcess::NotRunning);
        QTRY_COMPARE(defaultTerm.state(), QProcess::NotRunning);
        QCOMPARE(handlesTerm.exitStatus(), QProcess::NormalExit);
        QCOMPARE(handlesTerm.exitCode(), 42);
        QCOMPARE(defaultTerm.exitStatus(), QProcess::CrashExit);
        QCOMPARE(defaultTerm.exitCode(), SIGTERM);
        QCOMPARE(About::signalTargets(*prepared, SIGTERM).ended, 0);
        QCOMPARE(sends, 2);
        QCOMPARE(otherSession.state(), QProcess::Running);
        QCOMPARE(otherScope.state(), QProcess::Running);
    }

    void endTaskKeepsVerifiedProcessIdentity()
    {
        const auto executable = QStandardPaths::findExecutable(u"sleep"_s);
        QVERIFY(!executable.isEmpty());
        QProcess selected;
        QProcess otherSession;
        QProcess windowless;
        QProcess otherScope;
        const auto cleanup = qScopeGuard([&] {
            for (auto *child : {&selected, &otherSession, &windowless, &otherScope}) {
                if (child->state() != QProcess::NotRunning) {
                    child->kill();
                    child->waitForFinished();
                }
            }
        });
        QVERIFY(startEndTaskChild(selected, executable, ":72"));
        QVERIFY(startEndTaskChild(otherSession, executable, ":73"));
        QVERIFY(startEndTaskChild(windowless, executable, ":72"));
        QVERIFY(startEndTaskChild(otherScope, executable, ":72"));

        QFile cgroup(u"/proc/self/cgroup"_s);
        QVERIFY(cgroup.open(QIODevice::ReadOnly));
        QString scope;
        for (const auto &line : cgroup.readAll().split('\n')) {
            if (line.startsWith("0::"))
                scope = QString::fromUtf8(line.mid(3));
        }
        if (scope.isEmpty())
            QSKIP("Requires a unified cgroup hierarchy");

        const auto pid = [](const QProcess &process) { return QString::number(process.processId()); };
        About::AppMemory app;
        app.id = u"test-owned-children"_s;
        app.pids = {pid(selected), pid(otherSession), pid(windowless), pid(otherScope)};
        for (const auto &id : app.pids)
            app.scopes.insert(id, scope);
        app.scopes[pid(otherScope)] = scope + u"-other"_s;
        auto source = About::systemEndTaskSource(About::systemPaths());
        // The children share the test runner's cgroup and have no installed entry.
        source.attributedPids = [&](const QString &, const auto &) { return app.pids; };
        const auto prepared = About::prepareEndTask(app, {{}, ":72"}, source);
        QCOMPARE(About::endTargetCount(*prepared), 2);
        QCOMPARE(About::endTargetSkips(*prepared).session, 1);
        QCOMPARE(About::endTargetSkips(*prepared).identity, 1);
        const auto result = About::endTask(*prepared);
        QCOMPARE(result.ended, 2);
        QCOMPARE(result.failed, 0);
        for (auto *process : {&selected, &windowless}) {
            QVERIFY(process->waitForFinished());
            QCOMPARE(process->exitStatus(), QProcess::CrashExit);
            QCOMPARE(process->exitCode(), SIGKILL);
        }
        QCOMPARE(otherSession.state(), QProcess::Running);
        QCOMPARE(otherScope.state(), QProcess::Running);
    }

    void endTaskLocked_data()
    {
        QTest::addColumn<int>("sessions");
        QTest::addColumn<QString>("change");
        QTest::addColumn<int>("prepared");
        QTest::addColumn<int>("ended");
        QTest::newRow("one-session") << 1 << QString() << 1 << 1;
        QTest::newRow("two-sessions") << 2 << QString() << 0 << 0;
        QTest::newRow("unknown-sessions") << -1 << QString() << 0 << 0;
        QTest::newRow("only-environment-hidden") << 1 << u"exe-shown"_s << 0 << 0;
        QTest::newRow("no-unit") << 1 << u"unscoped"_s << 0 << 0;
        QTest::newRow("setuid") << 1 << u"setuid"_s << 0 << 0;
        QTest::newRow("no-command") << 1 << u"no-command"_s << 0 << 0;
        // Changed while the confirmation was open.
        QTest::newRow("new-command") << 1 << u"later-command"_s << 1 << 0;
        QTest::newRow("new-name") << 1 << u"later-name"_s << 1 << 0;
        QTest::newRow("setuid-exec") << 1 << u"later-setuid"_s << 1 << 0;
        QTest::newRow("unlocked") << 1 << u"later-unlocked"_s << 1 << 0;
        QTest::newRow("other-unit") << 1 << u"later-unit"_s << 1 << 0;
    }

    void endTaskLocked()
    {
        QFETCH(int, sessions);
        QFETCH(QString, change);
        QFETCH(int, prepared);
        QFETCH(int, ended);
        EndTaskFixture f;
        f.sessions = sessions;
        f.process(101, "/app-example.scope", "DISPLAY=:3");
        f.lock(101);
        About::AppMemory app;
        app.id = u"example"_s;
        app.pids = {u"101"_s};
        if (change == u"unscoped")
            app.controlExecutables.insert(u"101"_s, u"/usr/bin/sleep"_s);
        else
            app.scopes.insert(u"101"_s, u"/app-example.scope"_s);
        if (change == u"exe-shown")
            QVERIFY(QFile::remove(f.dir.filePath(u"proc/101/locked"_s)));
        else if (change == u"setuid")
            f.command(101, "vault", "vault", 0);
        else if (change == u"no-command")
            QVERIFY(QFile::remove(f.dir.filePath(u"proc/101/cmdline"_s)));

        const auto targets = About::prepareEndTask(app, {{}, ":3"}, f.source);
        QCOMPARE(About::endTargetCount(*targets), prepared);
        if (change == u"later-command")
            f.command(101, "vault", "other", f.paths.uid);
        else if (change == u"later-name")
            f.command(101, "other", "vault", f.paths.uid);
        else if (change == u"later-setuid")
            f.command(101, "vault", "vault", 0);
        else if (change == u"later-unlocked")
            f.unlock(101);
        else if (change == u"later-unit")
            f.write(u"proc/101/cgroup"_s, "0::/app-other.scope\n");
        const auto result = About::endTask(*targets);
        QCOMPARE(result.ended, ended);
        QCOMPARE(result.failed, 0);
        QCOMPARE(result.skipped.total(), 1 - ended);
        QCOMPARE(f.sent.size(), ended);
    }

    // Rows and actions together: what the row counts, what is accepted after
    // something changed, and what gets a signal.
    void endTaskOwnership_data()
    {
        using Pids = QSet<int>;
        QTest::addColumn<QString>("row");
        QTest::addColumn<Pids>("counted");
        QTest::addColumn<int>("prepared");
        QTest::addColumn<Pids>("sent");
        const Pids all{100, 101, 102};
        QTest::newRow("unchanged") << u"vault"_s << all << 3 << all;
        // The proof changes while the confirmation is open, or before it.
        QTest::newRow("new-child") << u"vault"_s << all << 3 << Pids{101};
        QTest::newRow("new-child-early") << u"vault"_s << all << 1 << Pids{101};
        QTest::newRow("child-left") << u"vault"_s << all << 3 << Pids{};
        QTest::newRow("entry-hidden") << u"vault"_s << all << 3 << Pids{};
        QTest::newRow("new-entry") << u"vault"_s << all << 3 << Pids{100, 101};
        // Later targets keep their proof when the first one ends.
        QTest::newRow("main-ends-first") << u"vault"_s << all << 3 << all;
        // What started it doesn't matter, as in the unit it came from.
        QTest::newRow("new-ancestor") << u"vault"_s << all << 3 << all;
        QTest::newRow("started-by-other-app") << u"vault"_s << all << 3 << all;
        // A path in another mount namespace names no app for what is below it.
        QTest::newRow("mount-above") << u"vault"_s << Pids{100, 101, 102} << 3 << Pids{100, 101, 102};
        QTest::newRow("started-by-dbus") << u"vault"_s << all << 3 << all;
        // Below a D-Bus service there are no rows, unless a unit proves better.
        QTest::newRow("dbus-proof-lost") << u"editor"_s << Pids{104} << 1 << Pids{};
        QTest::newRow("dbus-with-launcher") << u"rival"_s << all << 3 << all;
        QTest::newRow("dbus-with-launcher-lost") << u"rival"_s << all << 3 << Pids{};
        QTest::newRow("dbus-later") << u"editor"_s << Pids{104} << 1 << Pids{};
        // A child that proves where it started, but isn't a target itself.
        QTest::newRow("child-other-display") << u"vault"_s << all << 2 << Pids{100, 102};
        // Bitwarden's own package hides only the main process.
        QTest::newRow("main-hides-alone") << u"vault"_s << all << 3 << all;
        // Only the same program proves anything. A unit can be made for a child.
        QTest::newRow("child-is-other-app") << u"rival"_s << Pids{101} << 1 << Pids{101};
        QTest::newRow("child-names-other-app") << u"vault"_s << Pids{101} << 0 << Pids{};
        QTest::newRow("child-hidden-same-name") << u"vault"_s << all << 3 << all;
        QTest::newRow("nested") << u"vault"_s << all << 3 << all;
        QTest::newRow("nested-inner") << u"rival"_s << Pids{200, 201} << 2 << Pids{200, 201};
        // The scope of any Electron app has Chromium's name, installed or not.
        QTest::newRow("chromium-installed") << u"vault"_s << all << 3 << all;
        QTest::newRow("chromium-invisible") << u"vault"_s << all << 3 << all;
        QTest::newRow("chromium-running") << u"org.chromium.Chromium"_s << Pids{110} << 1 << Pids{110};
        QTest::newRow("chromium-no-proof") << u"org.chromium.Chromium"_s << Pids{110} << 1 << Pids{110};
        QTest::newRow("chromium-main-gone") << u"org.chromium.Chromium"_s << Pids{110} << 1 << Pids{110};
        // The nearest app counts, in any unit.
        QTest::newRow("apps-in-moved") << u"rival"_s << Pids{103} << 1 << Pids{103};
        QTest::newRow("apps-in-moved-nearest") << u"editor"_s << Pids{104, 105} << 2 << Pids{104, 105};
        QTest::newRow("apps-in-unit") << u"rival"_s << Pids{101} << 1 << Pids{101};
        QTest::newRow("apps-in-unit-return") << u"vault"_s << Pids{100, 102, 103} << 3 << Pids{100, 102, 103};
        QTest::newRow("app-in-unnamed") << u"editor"_s << Pids{104} << 1 << Pids{104};
        // Counted with what started it, but nothing proves that it belongs there.
        QTest::newRow("helper-in-unnamed") << u"rival"_s << Pids{60, 104} << 1 << Pids{60};
        QTest::newRow("app-with-hidden-helper") << u"rival"_s << Pids{101, 102} << 2 << Pids{101, 102};
        // Paths in another mount namespace say nothing.
        QTest::newRow("mount-main") << u"vault"_s << all << 3 << all;
        QTest::newRow("mount-helper") << u"vault"_s << all << 3 << all;
        QTest::newRow("mount-below-hidden") << u"vault"_s << all << 1 << Pids{100};
        // Hidden apps that name themselves, inside another app's unit.
        QTest::newRow("same-file-name") << u"vault"_s << all << 1 << Pids{100};
        QTest::newRow("between-other-app") << u"rival"_s << Pids{101, 102, 103} << 1 << Pids{101};
    }

    void endTaskOwnership()
    {
        using Pids = QSet<int>;
        QFETCH(QString, row);
        QFETCH(Pids, counted);
        QFETCH(int, prepared);
        QFETCH(Pids, sent);
        const auto test = QString::fromLatin1(QTest::currentDataTag());
        EndTaskFixture f;
        const auto slice = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
        QHash<QString, QByteArray> members;
        QHash<int, QString> names;
        const auto namespaceOf = [&](const QString &pid) {
            QVERIFY(QDir().mkpath(f.dir.filePath(u"proc/%1/ns"_s.arg(pid))));
            QCOMPARE(::symlink("mnt:[1]", QFile::encodeName(f.dir.filePath(u"proc/%1/ns/mnt"_s.arg(pid))).constData()), 0);
        };
        const auto program = [&](const QString &name) {
            f.write(u"programs/"_s + name, "program");
            return QFileInfo(f.dir.filePath(u"programs/"_s + name)).canonicalFilePath();
        };
        const auto add = [&](int pid, int parent, const QString &name, const QString &unit, bool hidden = false) {
            f.process(pid, unit.isEmpty() ? QByteArray("/other.slice") : (slice + unit).toUtf8(), "DISPLAY=:3", program(name));
            const auto root = u"proc/%1/"_s.arg(pid);
            const auto comm = QFileInfo(name).fileName().toUtf8();
            // Chromium's helpers run the same program and name their kind.
            const bool helper = names.value(parent) == name;
            names.insert(pid, name);
            f.command(pid, comm, program(name).toUtf8() + '\0' + (helper ? "--type=zygote"_ba + '\0' : QByteArray()), f.paths.uid, parent);
            f.write(root + u"comm"_s, comm + '\n');
            if (!QFileInfo::exists(f.dir.filePath(root + u"ns"_s)))
                namespaceOf(QString::number(pid));
            if (hidden) {
                f.write(root + u"locked"_s, {});
                QCOMPARE(::chmod(QFile::encodeName(f.dir.filePath(root + u"environ"_s)).constData(), 0), 0);
            }
            if (!unit.isEmpty()) {
                members[unit] += QByteArray::number(pid) + '\n';
                f.write(u"sys/fs/cgroup"_s + slice + unit + u"/cgroup.procs"_s, members[unit]);
            }
        };
        const auto entry = [&](const QString &id, const QString &name, const QByteArray &extra = {}) {
            f.write(u"share/applications/%1.desktop"_s.arg(id), "[Desktop Entry]\nType=Application\nName=" + id.toUtf8()
                    + "\nExec=" + program(name).toUtf8() + '\n' + extra);
        };
        f.paths.dataDirs = {f.dir.filePath(u"share"_s)};
        namespaceOf(u"self"_s);
        entry(u"vault"_s, u"vault"_s);
        entry(u"rival"_s, u"rival"_s);

        const auto unit = u"app-vault@1.service"_s;
        const auto moved = u"app-org.chromium.Chromium-100.scope"_s;
        const auto chromium = u"org.chromium.Chromium"_s;
        const auto otherMount = [&](int pid) {
            const auto link = f.dir.filePath(u"proc/%1/ns/mnt"_s.arg(pid));
            QVERIFY(QFile::remove(link));
            QCOMPARE(::symlink("mnt:[2]", QFile::encodeName(link).constData()), 0);
        };
        entry(u"editor"_s, u"editor"_s);
        if (test == u"same-file-name") {
            entry(u"rival"_s, u"other/vault"_s);
            add(100, 1, u"vault"_s, unit);
            add(101, 100, u"other/vault"_s, unit, true);
            add(102, 101, u"helper"_s, unit);
        } else if (test == u"between-other-app") {
            add(100, 1, u"vault"_s, unit);
            add(101, 100, u"rival"_s, unit);
            add(102, 101, u"vault"_s, unit, true);
            add(103, 102, u"helper"_s, unit);
        } else if (test.startsWith(u"apps-in-unit")) {
            add(100, 1, u"vault"_s, unit);
            add(101, 100, u"rival"_s, unit);
            add(102, 101, u"vault"_s, unit);
            add(103, 102, u"helper"_s, unit);
        } else if (test == u"app-with-hidden-helper") {
            add(100, 1, u"vault"_s, unit);
            add(101, 100, u"rival"_s, unit);
            add(102, 101, u"helper"_s, unit, true);
        } else if (test == u"mount-above") {
            add(100, 1, u"vault"_s, unit);
            add(101, 100, u"rival"_s, unit);
            add(102, 101, u"helper"_s, unit);
            otherMount(101);
        } else if (test == u"mount-below-hidden") {
            add(100, 1, u"vault"_s, unit);
            add(101, 100, u"rival"_s, unit, true);
            add(102, 101, u"helper"_s, unit);
            otherMount(102);
        } else {
            if (test.startsWith(u"chromium")) {
                const bool invisible = test == u"chromium-invisible";
                entry(chromium, u"chromium"_s, invisible ? "NoDisplay=true\n" : "");
                if (!invisible)
                    add(110, 1, u"chromium"_s, u"app-org.chromium.Chromium-110.scope"_s);
            }
            const bool started = test == u"started-by-other-app";
            if (test == u"new-ancestor")
                add(50, 1, u"shell"_s, {});
            else if (started)
                add(50, 1, u"rival"_s, u"app-rival@2.service"_s);
            const bool dbus = test == u"started-by-dbus" || test == u"dbus-proof-lost" || test.startsWith(u"dbus-with");
            const bool launcher = test.startsWith(u"dbus-with");
            if (dbus)
                add(50, 1, u"shell"_s, u"app-dbus-example.slice/dbus-example.service"_s);
            const bool gone = test == u"chromium-main-gone";
            const bool mount = test == u"mount-main";
            if (!gone) {
                // Its path can look like another app's from out here.
                const bool alone = test == u"main-hides-alone";
                add(100, test == u"new-ancestor" || started || dbus ? 50 : 1,
                    mount || launcher ? u"rival"_s : alone ? u"vault"_s : u"electron"_s, moved, !mount && !launcher);
                if (mount)
                    otherMount(100);
            }
            if (test != u"chromium-no-proof") {
                const bool other = test == u"child-is-other-app" || test == u"child-names-other-app";
                add(101, gone ? 1 : 100, other || launcher || mount ? u"rival"_s
                    : test == u"main-hides-alone" ? u"vault"_s : u"electron"_s, unit,
                    test == u"child-names-other-app" || test == u"child-hidden-same-name");
                if (mount)
                    otherMount(101);
            }
            if (test == u"child-other-display")
                f.write(u"proc/101/environ"_s, "DISPLAY=:4");
            add(102, gone ? 1 : 100, test == u"mount-helper" ? u"rival"_s : u"helper"_s, moved);
            if (test == u"mount-helper")
                otherMount(102);
            if (test == u"app-in-unnamed" || test == u"helper-in-unnamed" || test == u"dbus-later") {
                add(60, 1, u"rival"_s, u"app-rival@2.service"_s);
                add(104, test == u"dbus-later" ? 1 : 60, test == u"helper-in-unnamed" ? u"helper"_s : u"editor"_s,
                    u"app-missing-9.scope"_s);
            } else if (test == u"dbus-proof-lost") {
                add(104, 100, u"editor"_s, moved);
            }
            if (test.startsWith(u"nested")) {
                add(200, 102, u"electron"_s, u"app-org.chromium.Chromium-200.scope"_s);
                add(201, 200, u"electron"_s, u"app-rival@1.service"_s);
            } else if (test.startsWith(u"apps-in-moved")) {
                add(103, 102, u"rival"_s, moved);
                add(104, 103, u"editor"_s, moved);
                add(105, 104, u"helper"_s, moved);
            }
        }

        About::MemoryCollector collector(f.paths);
        f.source.attributedPids = [&](const QString &id, const auto &scopes) { return collector.scopedControlPids(id, scopes); };
        const auto apps = collector.read(u"System"_s).apps;
        auto found = std::ranges::find(apps, row, &About::AppMemory::id);
        QVERIFY(found != apps.end());
        Pids pids;
        for (const auto &pid : found->pids)
            pids.insert(pid.toInt());
        QCOMPARE(pids, counted);

        if (test == u"new-child-early")
            add(103, 100, u"electron"_s, u"app-rival@1.service"_s);
        const bool ends = test == u"main-ends-first";
        if (ends) {
            f.source.sendSignal = [&](int fd, int signal) {
                const int pid = f.handles.value(fd);
                f.sent.append({pid, signal});
                if (pid == 100) {
                    QFile::remove(f.dir.filePath(u"proc/100/stat"_s));
                    f.command(101, "electron", program(u"electron"_s).toUtf8() + '\0', f.paths.uid);
                    f.command(102, "helper", program(u"helper"_s).toUtf8() + '\0', f.paths.uid);
                }
                return 0;
            };
        }
        const auto targets = About::prepareEndTask(*found, {{}, ":3"}, f.source);
        QCOMPARE(About::endTargetCount(*targets), prepared);
        if (test == u"new-child") {
            add(103, 100, u"electron"_s, u"app-rival@1.service"_s);
        } else if (test == u"new-ancestor") {
            add(50, 1, u"rival"_s, {});
        } else if (test == u"new-entry") {
            // The helper's program gets a launcher of its own.
            entry(u"rival"_s, u"helper"_s);
        } else if (test == u"dbus-later") {
            add(50, 1, u"shell"_s, u"app-dbus-example.slice/dbus-example.service"_s);
            f.command(104, "editor", program(u"editor"_s).toUtf8() + '\0', f.paths.uid, 50);
        } else if (test == u"child-left" || test == u"dbus-proof-lost" || test == u"dbus-with-launcher-lost") {
            f.write(u"proc/101/cgroup"_s, "0::/other.slice\n");
        } else if (test == u"entry-hidden") {
            entry(u"vault"_s, u"vault"_s, "NoDisplay=true\n");
        }
        for (const int signal : {SIGTERM, SIGKILL}) {
            f.sent.clear();
            About::signalTargets(*targets, signal);
            Pids got;
            for (const auto &[pid, number] : f.sent) {
                QCOMPARE(number, signal);
                got.insert(pid);
            }
            QCOMPARE(got, sent);
            if (ends)
                break;
        }
    }

    // A program can change without a new PID, start time or name, and it can
    // hide later. Real processes, since the kernel has to show it.
    void rowsFollowChangedProgram_data()
    {
        QTest::addColumn<bool>("hides");
        QTest::newRow("exec") << false;
        QTest::newRow("hides") << true;
    }

    void rowsFollowChangedProgram()
    {
        QFETCH(bool, hides);
        Fixture f;
        QProcess child;
        const auto cleanup = qScopeGuard([&] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished();
            }
        });
        const auto copy = [&](const QString &name, const QString &source) {
            const auto path = f.dir.filePath(name);
            QVERIFY(QDir().mkpath(QFileInfo(path).path()));
            QVERIFY(QFile::copy(source, path));
        };
        const auto first = hides ? QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath() : f.dir.filePath(u"a/client"_s);
        if (!hides) {
            copy(u"a/client"_s, QStandardPaths::findExecutable(u"bash"_s));
            copy(u"b/client"_s, QStandardPaths::findExecutable(u"sleep"_s));
        }
        const auto entry = [&](const QByteArray &id, const QString &path) {
            f.write(u"share/applications/%1.desktop"_s.arg(QString::fromLatin1(id)),
                    "[Desktop Entry]\nType=Application\nName=" + id + "\nExec=\"" + path.toUtf8() + "\"\n");
        };
        f.paths.dataDirs = {f.dir.filePath(u"share"_s)};
        entry("a", first);
        entry("b", f.dir.filePath(u"b/client"_s));
        child.start(first, hides ? QStringList{u"--hide-later"_s}
                                 : QStringList{u"-c"_s, u"echo ready; read x; exec \"$0\" 30"_s, f.dir.filePath(u"b/client"_s)});
        QVERIFY(child.waitForStarted() && child.waitForReadyRead());
        const auto pid = QString::number(child.processId());
        QVERIFY(QDir().mkpath(f.dir.filePath(u"proc"_s)));
        QVERIFY(QFile::link(u"/proc/"_s + pid, f.dir.filePath(u"proc/"_s + pid)));
        QVERIFY(QFile::link(u"/proc/self"_s, f.dir.filePath(u"proc/self"_s)));
        f.write(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/app-b@1.service/cgroup.procs"_s.arg(f.paths.uid),
                pid.toLatin1() + '\n');
        About::MemoryCollector collector(f.paths);
        const auto owner = [&] {
            for (const auto &app : collector.read(u"System"_s).apps) {
                if (app.pids.contains(pid))
                    return app.id;
            }
            return QString();
        };
        QCOMPARE(owner(), u"a"_s);
        const auto name = [&] {
            QFile file(u"/proc/%1/comm"_s.arg(pid));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const auto before = name();
        const auto executable = [&] { return QFile::symLinkTarget(u"/proc/%1/exe"_s.arg(pid)); };
        QCOMPARE(executable(), first);
        child.write("go\n");
        QTRY_VERIFY(executable() != first);
        QCOMPARE(name(), before);
        QCOMPARE(owner(), u"b"_s);
    }

    void endTaskLockedChild()
    {
        QProcess child;
        const auto cleanup = qScopeGuard([&] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished();
            }
        });
        child.start(QCoreApplication::applicationFilePath(), {u"--locked-child"_s});
        QVERIFY(child.waitForStarted() && child.waitForReadyRead());
        const auto pid = QString::number(child.processId());
        const auto root = u"/proc/"_s + pid;
        QVERIFY(QFile::symLinkTarget(root + u"/exe"_s).isEmpty());
        QVERIFY(!QFile(root + u"/environ"_s).open(QIODevice::ReadOnly));
        QFile cgroup(root + u"/cgroup"_s);
        QVERIFY(cgroup.open(QIODevice::ReadOnly));
        const auto unit = cgroup.readAll().split('\n').constFirst();
        if (!unit.startsWith("0::/") || unit == "0::/")
            QSKIP("Requires a cgroup v2 unit");
        About::AppMemory app;
        app.id = u"test-owned-child"_s;
        app.pids.insert(pid);
        app.scopes.insert(pid, QString::fromUtf8(unit.sliced(3)));
        auto source = About::systemEndTaskSource(About::systemPaths());
        source.graphicalSessions = [] { return 1; };
        source.attributedPids = {}; // The test runner's unit isn't an app's.
        const auto targets = About::prepareEndTask(app, {{}, ":72"}, source);
        QCOMPARE(About::endTargetCount(*targets), 1);
        QCOMPARE(About::endTask(*targets).ended, 1);
        QVERIFY(child.waitForFinished());
        QCOMPARE(child.exitStatus(), QProcess::CrashExit);
    }

    void endTaskPidReuse()
    {
        const auto executable = QStandardPaths::findExecutable(u"sleep"_s);
        QVERIFY(!executable.isEmpty());
        const QByteArray outer = qgetenv("PTM_TEST_OUTER_PID_NAMESPACE");
        struct stat pidNamespace{};
        QCOMPARE(stat("/proc/self/ns/pid", &pidNamespace), 0);
        const auto ownNamespace = QByteArray::number(qulonglong(pidNamespace.st_ino));
        if (outer.isEmpty()) {
            const auto unshare = QStandardPaths::findExecutable(u"unshare"_s);
            const QStringList nsArgs{u"--user"_s, u"--map-root-user"_s, u"--pid"_s, u"--fork"_s, u"--mount-proc"_s};
            QProcess probe;
            probe.start(unshare, nsArgs + QStringList{u"/usr/bin/test"_s, u"-w"_s, u"/proc/sys/kernel/ns_last_pid"_s});
            if (!probe.waitForStarted() || !probe.waitForFinished() || probe.exitCode() != 0)
                QSKIP("Requires an isolated PID namespace with a writable ns_last_pid");
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert(u"PTM_TEST_OUTER_PID_NAMESPACE"_s, QString::fromLatin1(ownNamespace));
            QProcess nested;
            nested.setProcessEnvironment(env);
            nested.start(unshare, nsArgs + QStringList{QCoreApplication::applicationFilePath(), u"endTaskPidReuse"_s,
                                                       u"-platform"_s, u"offscreen"_s});
            QVERIFY(nested.waitForStarted());
            QVERIFY(nested.waitForFinished());
            const auto log = nested.readAllStandardOutput() + nested.readAllStandardError();
            QVERIFY2(nested.exitCode() == 0 && log.contains("PASS   : AboutWindowTest::endTaskPidReuse()"), log.constData());
            return;
        }
        // ns_last_pid below affects only the namespace this test launched.
        QCOMPARE(getpid(), 1);
        QVERIFY(outer != ownNamespace);

        QProcess child;
        const auto cleanup = qScopeGuard([&] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished();
            }
        });
        QVERIFY(startEndTaskChild(child, executable, ":72"));
        const auto id = child.processId();
        const auto pid = QString::number(id);
        About::AppMemory app;
        app.id = u"test-owned-child"_s;
        app.pids.insert(pid);
        app.controlExecutables.insert(pid, QFileInfo(executable).canonicalFilePath());
        auto source = About::systemEndTaskSource(About::systemPaths());
        source.attributedPids = {}; // This app has no row.
        const auto prepared = About::prepareEndTask(app, {{}, ":72"}, source);
        QCOMPARE(About::endTargetCount(*prepared), 1);
        child.kill();
        QVERIFY(child.waitForFinished());

        QFile lastPid(u"/proc/sys/kernel/ns_last_pid"_s);
        QVERIFY(lastPid.open(QIODevice::WriteOnly));
        const auto before = QByteArray::number(id - 1);
        QCOMPARE(lastPid.write(before), before.size());
        QVERIFY(lastPid.flush());
        lastPid.close();
        QVERIFY(startEndTaskChild(child, executable, ":72"));
        QCOMPARE(child.processId(), id);
        const auto expired = About::endTask(*prepared);
        QCOMPARE(expired.ended, 0);
        QCOMPARE(expired.failed, 0);
        QCOMPARE(child.state(), QProcess::Running);
    }

    void refreshAndFocus()
    {
        QLocale::setDefault(QLocale::c());
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 67108864 kB\nMemAvailable: 40000000 kB\n");
        const auto icon = fixture.dir.filePath(u"icon.png"_s);
        QPixmap pixmap(16, 16);
        pixmap.fill(Qt::red);
        QVERIFY(pixmap.save(icon));
        fixture.app(u"files"_s, 100, "Files & Folders", "Icon=" + QFile::encodeName(icon) + '\n');
        fixture.pss(100, 1048575);

        About::AboutWindow window(fixture.paths);
        stopWhenHidden(window);
        window.show();
        auto *view = window.findChild<QTreeView *>();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 2);
        QCOMPARE(model->columnCount(), 4);
        QCOMPARE(model->headerData(0, Qt::Horizontal).toString(), u"Application"_s);
        QCOMPARE(model->headerData(1, Qt::Horizontal).toString(), u"CPU"_s);
        QVERIFY(model->headerData(1, Qt::Horizontal, Qt::ToolTipRole).toString().contains(u"CPU"_s));
        QCOMPARE(model->headerData(2, Qt::Horizontal).toString(), u"Memory"_s);
        QVERIFY(model->headerData(2, Qt::Horizontal, Qt::ToolTipRole).toString().contains(u"PSS"_s));
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of RAM"_s);
        QVERIFY(!view->hasFocus());
        const QPersistentModelIndex original(model->index(0, 0));
        QCOMPARE(original.data().toString(), u"Files & Folders"_s);
        QCOMPARE(plainTooltip(original.data(Qt::ToolTipRole).toString()), u"Files & Folders"_s);
        QCOMPARE(model->index(0, 1).data().toString(), u"—"_s);
        QCOMPARE(model->index(0, 2).data().toString(), u"1.0 GB"_s);
        const auto iconKey = original.data(Qt::DecorationRole).value<QIcon>().cacheKey();
        QVERIFY(iconKey != 0);
        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        QSignalSpy reset(model, &QAbstractItemModel::modelReset);
        QTest::qWait(2200);
        QVERIFY(changes.isEmpty());

        view->setCurrentIndex(original);
        view->setFocus();
        window.hide();
        fixture.pss(100, 2 * 1048576);
        fixture.app(u"editor"_s, 101, "Editor");
        fixture.pss(101, 128);
        QTest::qWait(2200);
        QCOMPARE(model->rowCount(), 2);
        QVERIFY(changes.isEmpty());
        window.show();
        QTRY_COMPARE(model->rowCount(), 3);
        QCOMPARE(original.row(), 1);
        QCOMPARE(view->currentIndex(), QModelIndex(original));
        QCOMPARE(original.data(Qt::DecorationRole).value<QIcon>().cacheKey(), iconKey);
        QCOMPARE(model->index(original.row(), 2).data().toString(), u"2.0 GB"_s);
        QCOMPARE(reset.size(), 0);

        window.showMinimized();
        fixture.pss(100, 4 * 1048576);
        QTest::qWait(2200);
        QCOMPARE(model->index(original.row(), 2).data().toString(), u"2.0 GB"_s);
        window.showNormal();
        QTRY_COMPARE(model->index(original.row(), 2).data().toString(), u"4.0 GB"_s);
        window.hide();
        QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/editor.desktop"_s)));
        window.show();
        QTRY_COMPARE(model->rowCount(), 2);
        QCOMPARE(original.row(), 0);
        QCOMPARE(view->currentIndex(), QModelIndex(original));
        QCOMPARE(reset.size(), 0);
    }

    void layoutAndTooltips()
    {
        QLocale::setDefault(QLocale::c());
        Fixture fixture;
        fixture.paths.desktops.clear(); // Only the kernel's name in the header.
        fixture.write(u"etc/os-release"_s, "NAME=\"Example \\\"Edition\\\" with a long distribution name meant to exercise text fitting\"\n");
        const QByteArray release = "kernel-with-&-and-a-version-number-long-enough-to-need-a-tooltip-" + QByteArray(100, '1');
        fixture.write(u"proc/sys/kernel/osrelease"_s, release + '\n');
        const auto swaps = u"proc/swaps"_s;
        const QByteArray header = "Filename Type Size Used Priority\n";
        fixture.write(swaps, header + "/dev/zram0 partition 65000000 0 10\n");

        About::AboutWindow window(fixture.paths);
        QTest::qWait(80);
        auto *view = window.findChild<QTreeView *>();
        QCOMPARE(view->model()->rowCount(), 0);
        window.show();
        const auto labelNamed = [&](const QString &name) {
            const auto labels = window.findChildren<QLabel *>();
            const auto it = std::ranges::find_if(labels, [&](QLabel *label) { return label->accessibleName() == name; });
            return it == labels.end() ? nullptr : *it;
        };
        auto *swap = labelNamed(u"Virtual Memory"_s);
        QVERIFY(swap);
        QTRY_COMPARE(swap->text(), u"62.0 GB compressed (zram)"_s);
        QLabel *identity = nullptr;
        for (auto *label : window.findChildren<QLabel *>()) {
            if (plainTooltip(label->toolTip()) == u"Linux "_s + QString::fromLatin1(release)) {
                identity = label;
            }
        }
        QVERIFY(identity);
        QVERIFY(identity->text().endsWith(u'…'));
        QVERIFY(identity->fontMetrics().horizontalAdvance(identity->text()) <= identity->contentsRect().width());

        const int width = window.width();
        const QString systemText = plainTooltip(identity->toolTip());
        const int textWidth = identity->fontMetrics().horizontalAdvance(systemText);
        const int extraWidth = textWidth - identity->contentsRect().width();
        window.resize(width + extraWidth + 16, window.height());
        QTRY_COMPARE(identity->text(), systemText);
        window.resize(width, window.height());
        QTRY_VERIFY(identity->text().endsWith(u'…'));

        auto font = window.font();
        font.setPointSize(24);
        window.setFont(font);
        QTRY_VERIFY(window.width() > width);
        QTRY_COMPARE(swap->text(), u"62.0 GB compressed (zram)"_s);
        QVERIFY(identity->fontMetrics().horizontalAdvance(identity->text()) <= identity->contentsRect().width());
        fixture.write(swaps, header + "/var/swap\\040&\\0401 file 1024000 0 -2\n");
        QTRY_COMPARE(plainTooltip(swap->toolTip()), u"/var/swap & 1"_s);
    }

    void iconThemeChange()
    {
        Fixture fixture;
        const auto oldSearchPaths = QIcon::themeSearchPaths();
        const auto oldTheme = QIcon::themeName();
        const auto restoreTheme = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearchPaths);
            QIcon::setThemeName(oldTheme);
        });

        const auto icon = [&](const QString &path, QColor color) {
            const auto file = fixture.dir.filePath(path);
            QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
            QPixmap pixmap(16, 16);
            pixmap.fill(color);
            QVERIFY(pixmap.save(file));
        };
        const QByteArray index = "[Icon Theme]\nName=Test\nDirectories=16x16/apps\n"
                                 "[16x16/apps]\nSize=16\nType=Fixed\nContext=Applications\n";
        fixture.write(u"first/index.theme"_s, index);
        fixture.write(u"second/index.theme"_s, index);
        icon(u"first/16x16/apps/application-x-executable.png"_s, Qt::red);
        icon(u"second/16x16/apps/application-x-executable.png"_s, Qt::green);
        icon(u"second/16x16/apps/about-test-theme-icon.png"_s, Qt::blue);
        for (const auto &name : {"computer", "sidebar-collapse", "applications-other", "system-run", "settings-configure"})
            icon(u"first/16x16/apps/%1.png"_s.arg(QLatin1String(name)), Qt::red);
        for (const auto &name : {"cpu", "application-menu", "view-list-icons", "view-list-details", "configure"})
            icon(u"second/16x16/apps/%1.png"_s.arg(QLatin1String(name)), Qt::blue);
        icon(u"file.png"_s, Qt::yellow);

        QIcon::setThemeSearchPaths({fixture.dir.path()});
        QIcon::setThemeName(u"first"_s);
        fixture.app(u"theme"_s, 100, "A Named", "Icon=about-test-theme-icon\n");
        fixture.app(u"default"_s, 101, "B Default");
        fixture.app(u"file"_s, 102, "C File", "Icon=" + QFile::encodeName(fixture.dir.filePath(u"file.png"_s)) + '\n');
        for (int pid : {100, 101, 102}) {
            fixture.pss(pid, 128);
        }

        About::AboutWindow window(fixture.paths);
        window.show();
        auto *view = window.findChild<QTreeView *>();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 4);
        const auto decoration = [&](int row) { return model->index(row, 0).data(Qt::DecorationRole).value<QIcon>(); };
        const auto color = [&](int row) { return decoration(row).pixmap(16).toImage().pixelColor(8, 8); };
        QCOMPARE(color(0), QColor(Qt::red));
        QCOMPARE(color(1), QColor(Qt::red));
        QTRY_COMPARE(color(2), QColor(Qt::yellow));

        const auto checkRailIcons = [&](QColor expected) {
            auto *list = window.findChild<QListWidget *>();
            auto *button = window.findChild<QToolButton *>(u"navigationToggle"_s);
            auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
            for (const auto &image : {list->item(0)->icon(), list->item(1)->icon(), list->item(2)->icon(), button->icon(), gear->icon()}) {
                QCOMPARE(image.pixmap(16).toImage().pixelColor(8, 8), expected);
            }
        };
        checkRailIcons(Qt::red);
        const auto fileKey = decoration(2).cacheKey();
        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        QSignalSpy resets(model, &QAbstractItemModel::modelReset);
        const QPersistentModelIndex current(model->index(0, 0));
        view->setCurrentIndex(current);
        QIcon::setThemeName(u"second"_s);
        QEvent themeChange(QEvent::ThemeChange);
        QCoreApplication::sendEvent(qApp, &themeChange);
        QTRY_COMPARE_WITH_TIMEOUT(color(0), QColor(Qt::blue), 1000);
        checkRailIcons(Qt::blue);
        QCOMPARE(color(1), QColor(Qt::green));
        QCOMPARE(decoration(2).cacheKey(), fileKey);
        QCOMPARE(view->currentIndex(), QModelIndex(current));
        QVERIFY(resets.isEmpty());
        QCOMPARE(changes.size(), 2);
        for (const auto &change : changes) {
            QCOMPARE(change[2].value<QList<int>>(), QList<int>{Qt::DecorationRole});
        }

        QIcon::setThemeName(u"first"_s);
        QEvent styleChange(QEvent::StyleChange);
        QCoreApplication::sendEvent(&window, &styleChange);
        QTRY_COMPARE_WITH_TIMEOUT(color(0), QColor(Qt::red), 1000);
        checkRailIcons(Qt::red);
        QCOMPARE(color(1), QColor(Qt::red));
        QCOMPARE(decoration(2).cacheKey(), fileKey);

        QIcon::setThemeName(u"second"_s);
        // Exercise the process-local signal without broadcasting to the session.
        Q_EMIT KIconLoader::global()->iconChanged(KIconLoader::Desktop);
        QTRY_COMPARE_WITH_TIMEOUT(color(0), QColor(Qt::blue), 1000);
        checkRailIcons(Qt::blue);
        QCOMPARE(color(1), QColor(Qt::green));
        QCOMPARE(decoration(2).cacheKey(), fileKey);
    }

    // Drives that don't answer, steps of docs/plans/PLAN-NETWORK-DRIVES.md 3.5 to 3.7.
    void screenshotOnDeadDrive()
    {
        Fixture fixture;
        const auto originalConfig = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", originalConfig); });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        const auto net = fixture.dir.filePath(u"net"_s);
        QVERIFY(QDir().mkpath(net));
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(net + u"/Pictures"_s) + "\"\n");
        const auto box = [](const Window &window) -> QMessageBox * {
            for (auto *message : window.findChildren<QMessageBox *>())
                if (message->isVisible())
                    return message;
            return nullptr;
        };
        Hang hang(net);
        {
            Window window(fixture.paths);
            window.show();
            window.takeScreenshot();
            QTRY_COMPARE(hang.waiting(), 1);
            // Nothing of Qt's waits for it, so quitting doesn't either (#711).
            QVERIFY(QThreadPool::globalInstance()->waitForDone(2000));
            // One at a time.
            window.takeScreenshot();
            QTRY_VERIFY(box(window));
            QCOMPARE(box(window)->text(), u"The last screenshot is still being saved."_s);
            box(window)->accept();
            QTRY_VERIFY(!box(window));
            QCOMPARE(hang.waiting(), 1);
            // Told once that it takes long.
            const QPointer patience = window.findChild<QTimer *>(u"screenshotPatience"_s);
            QVERIFY(patience && patience->isActive() && patience->isSingleShot());
            QCOMPARE(patience->interval(), 10000);
            patience->start(1);
            QTRY_VERIFY(box(window));
            QVERIFY(box(window)->text().startsWith(u"The screenshot isn't saved yet."_s));
            QTest::qWait(20);
            QCOMPARE(window.findChildren<QMessageBox *>().size(), 1);
            // The result takes the place of the message.
            hang.release();
            QTRY_VERIFY(box(window) && box(window)->text().startsWith(u"Saved screenshot to "_s + net));
            QTRY_COMPARE(window.findChildren<QMessageBox *>().size(), 1);
            QVERIFY(!patience);
            box(window)->accept();
        }
        QCOMPARE(QDir(net + u"/Pictures"_s).entryList(QDir::Files).size(), 1);
        QVERIFY(hang.onMain().isEmpty());
    }

    // The file that names the Pictures folder can be on such a drive, too (#742).
    void screenshotWithDeadSettings()
    {
        Fixture fixture;
        const auto originalConfig = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", originalConfig); });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        const auto pictures = fixture.dir.filePath(u"Pictures"_s);
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(pictures) + "\"\n");
        Hang hang(fixture.dir.filePath(u"user-dirs.dirs"_s));
        Window window(fixture.paths);
        window.show();
        window.takeScreenshot();
        QTRY_COMPARE(hang.waiting(), 1);
        hang.release();
        QTRY_VERIFY(!window.findChildren<QMessageBox *>().isEmpty());
        QVERIFY(window.findChild<QMessageBox *>()->text().startsWith(u"Saved screenshot to "_s + pictures));
        QVERIFY(hang.onMain().isEmpty());
    }

    // What finishes after closing shows nothing and touches nothing of the window.
    void closesWhileScreenshotHangs()
    {
        Fixture fixture;
        const auto originalConfig = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", originalConfig); });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        const auto net = fixture.dir.filePath(u"net"_s);
        QVERIFY(QDir().mkpath(net));
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(net + u"/Pictures"_s) + "\"\n");
        Hang hang(net);
        auto window = std::make_unique<Window>(fixture.paths);
        window->show();
        window->takeScreenshot();
        QTRY_COMPARE(hang.waiting(), 1);
        QElapsedTimer elapsed;
        elapsed.start();
        window.reset();
        QVERIFY(elapsed.elapsed() < 3000); // Two seconds for a slow drive.
        QVERIFY(QThreadPool::globalInstance()->waitForDone(1000));
        QCOMPARE(hang.waiting(), 1);
        hang.release();
        QTRY_COMPARE(QDir(net + u"/Pictures"_s).entryList(QDir::Files).size(), 1);
        QCoreApplication::processEvents();
        for (auto *widget : QApplication::topLevelWidgets())
            QVERIFY(!qobject_cast<QMessageBox *>(widget));
    }

    // It ends when the window is closed but still there (#738).
    void screenshotEndsAfterClosing()
    {
        Fixture fixture;
        const auto originalConfig = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", originalConfig); });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        const auto net = fixture.dir.filePath(u"net"_s);
        QVERIFY(QDir().mkpath(net));
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(net + u"/Pictures"_s) + "\"\n");
        Hang hang(net);
        Window window(fixture.paths);
        window.show();
        window.takeScreenshot();
        QTRY_COMPARE(hang.waiting(), 1);
        window.close();
        hang.release();
        QTRY_VERIFY(!window.m_screenshotInFlight);
        QCOMPARE(QDir(net + u"/Pictures"_s).entryList(QDir::Files).size(), 1);
        QVERIFY(window.findChildren<QMessageBox *>().isEmpty());
    }

    // Closing gives the screenshot some time, but not something else that hangs (#734).
    void closesWhenOnlyTheScreenshotIsDone()
    {
        Fixture fixture;
        const auto originalConfig = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", originalConfig); });
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(fixture.dir.path()));
        fixture.write(u"user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + QFile::encodeName(fixture.dir.filePath(u"Pictures"_s)) + "\"\n");
        const auto net = fixture.dir.filePath(u"net"_s);
        QVERIFY(QDir().mkpath(net + u"/wayland-sessions"_s));
        auto paths = fixture.paths;
        paths.dataDirs = {net};
        Hang hang(net + u"/wayland-sessions"_s);
        auto window = std::make_unique<Window>(paths);
        window->show();
        QTRY_COMPARE(hang.waiting(), 1);
        window->takeScreenshot();
        QElapsedTimer elapsed;
        elapsed.start();
        window.reset();
        QVERIFY(elapsed.elapsed() < 1500);
        QCOMPARE(QDir(fixture.dir.filePath(u"Pictures"_s)).entryList(QDir::Files).size(), 1);
    }

    // The folders for the version of the desktop don't answer (#688).
    void desktopVersionOnDeadDrive()
    {
        Fixture fixture;
        fixture.write(u"proc/sys/kernel/osrelease"_s, "7.0.1-test\n");
        fixture.write(u"net/wayland-sessions/plasma.desktop"_s,
                      "[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n");
        const auto net = fixture.dir.filePath(u"net"_s);
        auto paths = fixture.paths;
        // Only the version is looked for there. The menu entries come with step 3.
        paths.dataDirs = {net};
        const auto folder = net + u"/wayland-sessions"_s;
        {
            Hang hang(folder);
            {
                Window window(paths);
                window.show();
                QTRY_COMPARE(window.m_systemText, u"Linux 7.0.1-test   •   KDE Plasma"_s);
                QTRY_COMPARE(hang.waiting(), 1);
                window.resize(900, 550);
                window.setPageInterval(Window::Page::Applications, Window::PageInterval::Paused);
                QTRY_VERIFY(!window.m_refreshActive && !window.m_layoutPending);
                QTRY_COMPARE(window.m_system->text(), window.m_systemText);
                hang.release();
                QTRY_COMPARE(window.m_systemText, u"Linux 7.0.1-test   •   KDE Plasma 6.8.3"_s);
                QCOMPARE(plainTooltip(window.m_system->toolTip()), window.m_systemText.simplified());
                // And on the label itself, without anything else that happens (#743).
                QTRY_VERIFY(window.m_system->text().contains(u"6.8.3"_s));
            }
            QVERIFY(hang.onMain().isEmpty());
        }
        Hang hang(folder);
        auto window = std::make_unique<Window>(paths);
        window->show();
        QTRY_COMPARE(hang.waiting(), 1);
        QElapsedTimer elapsed;
        elapsed.start();
        window.reset();
        QVERIFY(elapsed.elapsed() < 1000);
        QVERIFY(hang.onMain().isEmpty());
    }

    // plasmashell is looked for in PATH, but not by the window's thread (#688).
    void startWithDeadPathFolder()
    {
        QTemporaryDir dir;
        const auto original = qgetenv("PATH");
        const auto restore = qScopeGuard([&] { qputenv("PATH", original); });
        qputenv("PATH", QFile::encodeName(dir.path()) + ':' + original);
        Hang hang(dir.path());
        const auto paths = About::systemPaths();
        QVERIFY(!paths.dataDirs.isEmpty());
        QVERIFY(hang.onMain().isEmpty());
        QCOMPARE(hang.waiting(), 0);
    }

    // An icon with a full path is on a drive that doesn't answer (#689).
    void iconOnDeadDrive()
    {
        Fixture fixture;
        const auto oldSearchPaths = QIcon::themeSearchPaths();
        const auto oldTheme = QIcon::themeName();
        const auto restoreTheme = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearchPaths);
            QIcon::setThemeName(oldTheme);
        });
        const auto picture = [&](const QString &path, QColor color, int side) {
            const auto file = fixture.dir.filePath(path);
            QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
            QImage image(side, side, QImage::Format_ARGB32);
            image.fill(color);
            QVERIFY(image.save(file));
        };
        fixture.write(u"first/index.theme"_s, "[Icon Theme]\nName=Test\nDirectories=16x16/apps\n"
                                              "[16x16/apps]\nSize=16\nType=Fixed\nContext=Applications\n");
        picture(u"first/16x16/apps/application-x-executable.png"_s, Qt::red, 16);
        picture(u"net/large.png"_s, Qt::yellow, 256);
        picture(u"net/small.png"_s, Qt::green, 8);
        QIcon::setThemeSearchPaths({fixture.dir.path()});
        QIcon::setThemeName(u"first"_s);
        const auto net = fixture.dir.filePath(u"net"_s);
        fixture.app(u"large"_s, 100, "A Large", "Icon=" + QFile::encodeName(net) + "/large.png\n");
        fixture.app(u"small"_s, 101, "B Small", "Icon=" + QFile::encodeName(net) + "/small.png\n");
        for (int pid : {100, 101})
            fixture.pss(pid, 128);
        const auto color = [](const Window &window, int row) {
            const auto icon = window.m_apps->model()->index(row, 0).data(Qt::DecorationRole).value<QIcon>();
            const auto image = icon.pixmap(16).toImage();
            return image.isNull() ? QColor() : image.pixelColor(image.rect().center());
        };
        Hang hang(net);
        {
            Window window(fixture.paths);
            window.show();
            QTRY_COMPARE(window.m_apps->model()->rowCount(), 3);
            QTRY_COMPARE(hang.waiting(), 1); // One after another.
            QCOMPARE(color(window, 0), QColor(Qt::red));
            QCOMPARE(color(window, 1), QColor(Qt::red));
            window.grab();
            hang.release();
            QTRY_COMPARE(color(window, 0), QColor(Qt::yellow));
            QTRY_COMPARE(color(window, 1), QColor(Qt::green));
            // As large as it's drawn, and never larger than it is.
            const auto shown = [&](int row) {
                return window.m_apps->model()->index(row, 0).data(Qt::DecorationRole).value<QIcon>().pixmap(QSize(16, 16), window.devicePixelRatioF());
            };
            QCOMPARE(shown(0).size(), QSize(16, 16) * window.devicePixelRatioF());
            QCOMPARE(shown(0).deviceIndependentSize(), QSizeF(16, 16));
            QCOMPARE(shown(1).size(), QSize(8, 8));
            window.grab();
        }
        QVERIFY(hang.onMain().isEmpty());
    }

    // Two apps can use the same path one after the other (#733).
    void iconPathUsedAgain()
    {
        Fixture fixture;
        auto path = fixture.dir.filePath(u"icon.png"_s);
        const auto save = [&](QColor color) {
            QImage image(16, 16, QImage::Format_ARGB32);
            image.fill(color);
            QVERIFY(image.save(path));
        };
        Window window(fixture.paths);
        const auto apply = [&](const QString &id) {
            Window::Refresh result{};
            result.memory.emplace();
            if (!id.isEmpty()) {
                About::AppMemory row;
                row.id = row.name = id;
                row.icon = path;
                row.pids.insert(u"101"_s);
                result.memory->apps << row;
            }
            window.applyResult(result);
        };
        auto *model = window.m_apps->model();
        QList<QColor> seen;
        connect(model, &QAbstractItemModel::dataChanged, &window, [&](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
            if (roles == QList<int>{Qt::DecorationRole})
                seen << model->index(0, 0).data(Qt::DecorationRole).value<QIcon>().pixmap(16).toImage().pixelColor(8, 8);
        });
        save(Qt::red);
        apply(u"first"_s);
        QVERIFY(About::Detached::finished(std::chrono::seconds(5))); // Its picture waits for the event loop.
        apply({});
        save(Qt::blue);
        apply(u"second"_s);
        QTRY_VERIFY(!seen.isEmpty());
        QCOMPARE(seen, QList<QColor>{Qt::blue});
        // Nothing is read any more for rows that have gone meanwhile.
        Hang hang(fixture.dir.path());
        for (int i = 0; i < 4; ++i) {
            path = fixture.dir.filePath(QString::number(i) + u".png"_s);
            apply(u"app"_s);
            QTRY_COMPARE(hang.waiting(), 1);
        }
        apply({});
        hang.release();
        QVERIFY(About::Detached::finished(std::chrono::seconds(5)));
        QCOMPARE(hang.visits(), 1);
    }

    void headerNamesDesktop_data()
    {
        QTest::addColumn<QStringList>("desktops");
        QTest::addColumn<QString>("expected");
        QTest::newRow("plasma") << QStringList{u"KDE"_s} << u"Linux 7.0.1-test   •   KDE Plasma 6.8.3"_s;
        QTest::newRow("lxqt") << QStringList{u"LXQt"_s, u"kwin_wayland"_s} << u"Linux 7.0.1-test   •   LXQt 2.5.1"_s;
        QTest::newRow("other") << QStringList{u"sway"_s} << u"Linux 7.0.1-test"_s;
    }

    void headerNamesDesktop()
    {
        QFETCH(QStringList, desktops);
        QFETCH(QString, expected);
        Fixture fixture;
        fixture.paths.desktops = desktops;
        fixture.write(u"proc/sys/kernel/osrelease"_s, "7.0.1-test\n");
        fixture.write(u"usr/share/wayland-sessions/plasma.desktop"_s,
                      "[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n");
        fixture.write(u"usr/lib/liblxqt.so.2.5.1"_s, {});
        QVERIFY(QFile::link(u"liblxqt.so.2.5.1"_s, fixture.dir.filePath(u"usr/lib/liblxqt.so.2"_s)));
        About::AboutWindow window(fixture.paths);
        window.show();
        QTRY_COMPARE(window.m_systemText, expected);
    }

    void endTaskResultDoesNotBlock_data()
    {
        QTest::addColumn<int>("error");
        QTest::addColumn<QString>("expected");
        QTest::newRow("exited") << ESRCH << u"The verified processes have already exited."_s;
        QTest::newRow("failed") << EPERM << u"Termination requested for 0 processes. Could not end 1 processes."_s;
    }

    void endTaskResultDoesNotBlock()
    {
        QFETCH(int, error);
        QFETCH(QString, expected);
        const auto app = closeRow(u"editor"_s, {41001});
        EndTaskFixture fixture;
        fixture.process(41001);
        fixture.source.sendSignal = [&](int, int) {
            errno = error;
            return -1;
        };
        Window window(fixture.paths);
        window.m_endTaskSource = std::make_shared<About::EndTaskSource>(fixture.source);
        publishCloseRows(window, {app});
        selectCloseRow(window, app.name);
        window.m_endTask->trigger();
        QTRY_VERIFY(window.findChild<QMessageBox *>());
        const auto result = [&]() -> QMessageBox * {
            for (auto *box : window.findChildren<QMessageBox *>()) {
                if (box->isVisible() && box->text() == expected)
                    return box;
            }
            return nullptr;
        };
        // Everything after End Task has to be done while the message is open, and
        // the message must not run an event loop of its own (#628).
        bool enabledAgain = false, ended = false, sampledAgain = false;
        connect(window.m_endTask, &QAction::enabledChanged, &window, [&](bool enabled) { enabledAgain |= enabled; });
        const auto sampling = window.m_stop.get_token();
        std::optional<int> before, during;
        Qt::WindowModality modality = Qt::NonModal;
        QTimer check;
        connect(&check, &QTimer::timeout, &window, [&] {
            const int level = QThread::currentThread()->loopLevel();
            auto *box = result();
            if (!box) {
                before = level;
                return;
            }
            check.stop();
            during = level;
            ended = !window.m_endingTask && enabledAgain;
            sampledAgain = sampling.stop_requested();
            modality = box->windowModality();
            box->accept();
        });
        check.start(1);
        QTRY_VERIFY(before);
        QVERIFY(!sampling.stop_requested());
        for (auto *button : window.findChild<QMessageBox *>()->buttons()) {
            if (button->text() == u"End Task"_s)
                button->click();
        }
        QTRY_VERIFY(during);
        QCOMPARE(*during, *before);
        QVERIFY(ended);
        QVERIFY(sampledAgain);
        QCOMPARE(modality, Qt::WindowModal);
        QTRY_VERIFY(!window.findChild<QMessageBox *>());
    }

    void closesDuringVersionProbe()
    {
        Fixture fixture;
        fixture.write(u"plasmashell"_s, "#!/bin/sh\nprintf '%s' \"$$\" > \"$0.pid\"\nexec sleep 10\n");
        fixture.paths.plasmaShell = fixture.dir.filePath(u"plasmashell"_s);
        QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        auto window = std::make_unique<About::AboutWindow>(fixture.paths);
        window->show();
        QFile pidFile(fixture.paths.plasmaShell + u".pid"_s);
        QTRY_VERIFY(pidFile.size() > 0);
        QVERIFY(pidFile.open(QIODevice::ReadOnly));
        const auto procPath = u"/proc/"_s + QString::fromLatin1(pidFile.readAll());
        QElapsedTimer elapsed;
        elapsed.start();
        window.reset();
        QVERIFY(elapsed.elapsed() < 800);
        // Told to end, or it would go on for half a second.
        QVERIFY(About::Detached::finished(std::chrono::milliseconds(300)));
        QVERIFY(!QFileInfo::exists(procPath));
    }

    void saturatingSwapTotal()
    {
        QLocale::setDefault(QLocale::c());
        Fixture fixture;
        fixture.write(u"proc/swaps"_s,
                      "Filename Type Size Used Priority\n"
                      "/swap1 file 18446744073709551615 0 -2\n"
                      "/swap2 file 100 0 -3\n");
        About::AboutWindow window(fixture.paths);
        window.show();
        QLabel *swap = nullptr;
        for (auto *label : window.findChildren<QLabel *>()) {
            if (label->accessibleName() == u"Virtual Memory"_s) {
                swap = label;
            }
        }
        QVERIFY(swap);
        QTRY_VERIFY(swap->text().contains(u"GB"_s));
        QVERIFY(!swap->text().startsWith(u"0.1 MB"_s));
        QVERIFY(swap->text().contains(u"on 2"_s));
    }

    void systemInformationLayout()
    {
        const auto addPciGpu = [](Fixture &f, const QString &card, const QString &bdf, const QString &driver,
                                  const QByteArray &vendor, const QByteArray &device, const QByteArray &rev,
                                  const QByteArray &bootVga, const QByteArray &udevModel = {}) {
            const auto devRel = u"sys/devices/pci/"_s + bdf;
            f.write(devRel + u"/vendor"_s, vendor);
            f.write(devRel + u"/device"_s, device);
            f.write(devRel + u"/revision"_s, rev);
            f.write(devRel + u"/class"_s, "0x030000\n");
            f.write(devRel + u"/boot_vga"_s, bootVga);
            const auto drvDir = f.dir.filePath(u"sys/bus/pci/drivers/"_s + driver);
            QVERIFY(QDir().mkpath(drvDir));
            QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
            const auto cardDir = f.dir.filePath(u"sys/class/drm/"_s + card);
            QVERIFY(QDir().mkpath(cardDir));
            QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
            if (!udevModel.isEmpty()) {
                f.write(u"run/udev/data/+pci:"_s + bdf,
                        "E:ID_VENDOR_FROM_DATABASE=Vendor Corp\nE:ID_MODEL_FROM_DATABASE=" + udevModel + "\n");
            }
        };
        const auto addApps = [](Fixture &f, int count) {
            f.write(u"proc/meminfo"_s, "MemTotal: 67108864 kB\nMemAvailable: 50000000 kB\n");
            for (int i = 0; i < count; ++i) {
                f.app(u"app%1"_s.arg(i, 2, 10, QChar(u'0')), 200 + i, QByteArray("App ") + QByteArray::number(i));
                f.pss(200 + i, 1024 * (i + 1));
            }
        };
        const auto labelByText = [](const QWidget &w, const QString &text) -> QLabel * {
            for (auto *label : w.findChildren<QLabel *>()) {
                if (label->text() == text) {
                    return label;
                }
            }
            return nullptr;
        };
        const auto labelByAccessiblePrefix = [](const QWidget &w, const QString &prefix) -> QLabel * {
            for (auto *label : w.findChildren<QLabel *>()) {
                if (label->accessibleName().startsWith(prefix)) {
                    return label;
                }
            }
            return nullptr;
        };
        const auto hasFourVisibleRows = [](QTreeView *view) {
            if (view->model()->rowCount() < 4) {
                return false;
            }
            const int rowH = view->visualRect(view->model()->index(0, 0)).height();
            return rowH > 0 && view->viewport()->height() >= 4 * rowH;
        };

        // 1. Box title, pre-paint scaffold, and 0 GPUs.
        int baselineMinWidth = 0;
        {
            Fixture f;
            addApps(f, 8);
            About::AboutWindow window(f.paths);
            auto *box = window.findChild<QGroupBox *>();
            QVERIFY(box);
            QCOMPARE(box->title(), u"System Information"_s);
            // Scaffold present before show / before worker data arrives (#8).
            QVERIFY(labelByText(window, u"Processor"_s) != nullptr);
            QVERIFY(labelByText(window, u"GPU"_s) != nullptr);
            baselineMinWidth = window.minimumWidth();

            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            auto *cpuVal = labelByAccessiblePrefix(window, u"Processor: "_s);
            QVERIFY(cpuVal);
            QCOMPARE(cpuVal->accessibleName(), u"Processor: Unknown processor"_s);
            auto *gpuCap = labelByText(window, u"GPU"_s);
            QVERIFY(gpuCap);
            QVERIFY(gpuCap->isHidden());
            QVERIFY(hasFourVisibleRows(view));
        }

        // 2. One GPU: labeled "GPU", at least 4 table rows at opening size.
        {
            Fixture f;
            addApps(f, 8);
            f.write(u"proc/cpuinfo"_s, "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 9 5950X 16-Core Processor\n");
            addPciGpu(f, u"card0"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc0\n", "1\n");
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");

            About::AboutWindow window(f.paths);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            auto *gpuCap = labelByText(window, u"GPU"_s);
            QVERIFY(gpuCap && !gpuCap->isHidden());
            QVERIFY(labelByText(window, u"GPU 1"_s) == nullptr);
            auto *gpuVal = labelByAccessiblePrefix(window, u"GPU: "_s);
            QVERIFY(gpuVal);
            QCOMPARE(gpuVal->accessibleName(), u"GPU: AMD Radeon RX 9070 XT"_s);
            QVERIFY(plainTooltip(gpuVal->toolTip()).contains(u"0000:04:00.0"_s));
            QVERIFY(hasFourVisibleRows(view));
        }

        // 3. Two GPUs + Intel hybrid with favored cores (this machine's shape).
        {
            Fixture f;
            addApps(f, 8);
            f.write(u"proc/cpuinfo"_s,
                    "processor\t: 0\nvendor_id\t: GenuineIntel\n"
                    "model name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n"
                    "flags\t\t: fpu hwp\n");
            f.write(u"sys/devices/system/cpu/online"_s, "0-23\n");
            f.write(u"sys/devices/system/cpu/present"_s, "0-23\n");
            f.write(u"sys/devices/cpu_core/cpus"_s, "0-7\n");
            f.write(u"sys/devices/cpu_atom/cpus"_s, "8-23\n");
            for (int i = 0; i < 24; ++i) {
                f.write(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
                const QByteArray perf = (i == 1 || i == 4) ? "88\n" : (i < 8 ? "87\n" : "66\n");
                f.write(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), perf);
            }
            addPciGpu(f, u"card1"_s, u"0000:00:02.0"_s, u"i915"_s, "0x8086\n", "0x7d67\n", "0x06\n", "0\n",
                      "Arrow Lake-S [Intel Graphics]");
            addPciGpu(f, u"card2"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc0\n", "1\n");
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");

            About::AboutWindow window(f.paths);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            auto *cpuVal = labelByAccessiblePrefix(window, u"Processor: "_s);
            QVERIFY(cpuVal);
            QCOMPARE(cpuVal->accessibleName(), u"Processor: Intel Core Ultra 7 270K Plus"_s);
            const QString cpuTip = plainTooltip(cpuVal->toolTip());
            QVERIFY(cpuTip.contains(u"Intel(R) Core(TM) Ultra 7 270K Plus"_s));
            QVERIFY(cpuTip.contains(u"Favored: CPUs 1 and 4 (CPPC highest performance 88, other P-cores 87)"_s));
            // The count lines are computed but hidden (they move to the planned
            // CPU tab); the processor tooltip keeps the counts.
            auto *counts = labelByAccessiblePrefix(window, u"24 cores (8 P + 16 E), 24 threads"_s);
            auto *favored = labelByAccessiblePrefix(window, u"2 favored cores"_s);
            QVERIFY(counts && favored);
            QVERIFY(!counts->isVisible());
            QVERIFY(!favored->isVisible());
            QVERIFY(cpuTip.contains(u"24 cores (8 P + 16 E), 24 threads"_s));
            QVERIFY(labelByText(window, u"GPU 1"_s) != nullptr);
            QVERIFY(labelByText(window, u"GPU 2"_s) != nullptr);
            auto *gpu1 = labelByAccessiblePrefix(window, u"GPU 1: "_s);
            auto *gpu2 = labelByAccessiblePrefix(window, u"GPU 2: "_s);
            QVERIFY(gpu1 && gpu2);
            QCOMPARE(gpu1->accessibleName(), u"GPU 1: AMD Radeon RX 9070 XT"_s);
            QCOMPARE(gpu2->accessibleName(), u"GPU 2: Intel Graphics (Arrow Lake-S)"_s);
            QVERIFY(hasFourVisibleRows(view));
        }

        // 4. Five GPUs: extra row added, opening window grows to keep at least 4 table rows.
        {
            Fixture f;
            addApps(f, 8);
            f.write(u"proc/cpuinfo"_s, "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n");
            f.write(u"sys/devices/system/cpu/online"_s, "0-7\n");
            for (int i = 0; i < 8; ++i) {
                f.write(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
            }
            for (int i = 0; i < 5; ++i) {
                addPciGpu(f, u"card%1"_s.arg(i), u"0000:0%1:00.0"_s.arg(i + 1), u"amdgpu"_s,
                          "0x1002\n", "0x7550\n", "0xc0\n", i == 0 ? "1\n" : "0\n");
            }
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");

            About::AboutWindow window(f.paths);
            const int openHeight = window.height();
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            for (int i = 1; i <= 5; ++i) {
                auto *cap = labelByText(window, u"GPU %1"_s.arg(i));
                QVERIFY(cap && cap->isVisible());
            }
            QVERIFY(window.height() > openHeight);
            QVERIFY(hasFourVisibleRows(view));
        }

        // 4b. A bigger font before the first sample grows the opening window
        //     in both directions; it is still the opening size, so 5-GPU data
        //     still grows it to four rows (#56).
        {
            Fixture f;
            addApps(f, 8);
            for (int i = 0; i < 5; ++i) {
                addPciGpu(f, u"card%1"_s.arg(i), u"0000:0%1:00.0"_s.arg(i + 1), u"amdgpu"_s,
                          "0x1002\n", "0x7550\n", "0xc0\n", i == 0 ? "1\n" : "0\n");
            }
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");

            About::AboutWindow window(f.paths);
            const QSize openSize = window.size();
            QFont largerFont = window.font();
            largerFont.setPixelSize(QFontInfo(largerFont).pixelSize() + 10);
            window.setFont(largerFont);
            QTRY_VERIFY(window.width() > openSize.width());
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            QTRY_VERIFY(labelByText(window, u"GPU 5"_s) != nullptr);
            QTRY_VERIFY(hasFourVisibleRows(view));
        }

        // 5. User-resized window keeps its size when 5-GPU data arrives (#8).
        {
            Fixture f;
            addApps(f, 8);
            for (int i = 0; i < 5; ++i) {
                addPciGpu(f, u"card%1"_s.arg(i), u"0000:0%1:00.0"_s.arg(i + 1), u"amdgpu"_s,
                          "0x1002\n", "0x7550\n", "0xc0\n", i == 0 ? "1\n" : "0\n");
            }
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");

            About::AboutWindow window(f.paths);
            const QSize chosen(window.minimumWidth() + 120, window.height() + 90);
            window.resize(chosen);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            QVERIFY(labelByText(window, u"GPU 5"_s) != nullptr);
            QCOMPARE(window.size(), chosen);
        }

        // 5b. User shrank the window as far as it goes before 5-GPU data arrives
        //     (#19). Rule: the user's size wins; the window grows only to the
        //     layout's new minimum (Qt's floor) and never to the four-row target,
        //     with the table giving up rows first.
        {
            Fixture f;
            addApps(f, 8);
            for (int i = 0; i < 5; ++i) {
                addPciGpu(f, u"card%1"_s.arg(i), u"0000:0%1:00.0"_s.arg(i + 1), u"amdgpu"_s,
                          "0x1002\n", "0x7550\n", "0xc0\n", i == 0 ? "1\n" : "0\n");
            }
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");

            About::AboutWindow window(f.paths);
            window.resize(window.minimumWidth(), window.minimumSizeHint().height());
            const QSize chosen = window.size();
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 9);
            QTRY_VERIFY(labelByText(window, u"GPU 5"_s) != nullptr);
            QTRY_COMPARE(window.height(), std::max(chosen.height(), window.minimumSizeHint().height()));
            QCOMPARE(window.width(), chosen.width());
            QVERIFY(!hasFourVisibleRows(view));
        }

        // 6. 200-character GPU name: does not raise minimum width, elides, keeps full accessible name & tooltip.
        {
            Fixture f;
            addApps(f, 4);
            const QByteArray longName = "AMD " + QByteArray(196, 'X');
            addPciGpu(f, u"card0"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc0\n", "1\n");
            f.write(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\t" + longName + "\n");

            About::AboutWindow window(f.paths);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *view = window.findChild<QTreeView *>();
            QTRY_COMPARE(view->model()->rowCount(), 5);
            auto *gpuVal = labelByAccessiblePrefix(window, u"GPU: "_s);
            QVERIFY(gpuVal);
            QTRY_VERIFY(gpuVal->text().endsWith(u'…'));
            QCOMPARE(window.minimumWidth(), baselineMinWidth);
            QCOMPARE(gpuVal->accessibleName(), u"GPU: "_s + QString::fromLatin1(longName));
            QVERIFY(plainTooltip(gpuVal->toolTip()).contains(QString::fromLatin1(longName)));
        }
    }

    void steadyStateZeroRefitsAndCopies()
    {
        QLocale::setDefault(QLocale::c());
        Fixture f;
        f.write(u"proc/meminfo"_s, "MemTotal: 67108864 kB\nMemAvailable: 50000000 kB\n");
        f.write(u"proc/swaps"_s, "Filename Type Size Used Priority\n/dev/zram0 partition 65000000 0 10\n");
        f.write(u"proc/cpuinfo"_s,
                "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n");
        f.app(u"editor"_s, 101, "Editor");
        f.pss(101, 262144);

        About::AboutWindow window(f.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view = window.findChild<QTreeView *>();
        QTRY_COMPARE(view->model()->rowCount(), 2);
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        QTest::qWait(100); // Drain any initial layout pass.

        window.resetSteadyStateCounters();
        // Wait across a full 2 s sampling tick with unchanged inputs (#12).
        QTest::qWait(2400);
        const auto after = window.steadyStateCounters();
        QCOMPARE(after.machineInfoTransfers, 0);
        QCOMPARE(after.textRefits, 0);
    }

    void cpuColumnDisplayAndSteadyState()
    {
        QLocale::setDefault(QLocale::c());
        Fixture f;
        const auto setProcStat = [&](quint64 user, quint64 idle) {
            f.write(u"proc/stat"_s,
                    "cpu  " + QByteArray::number(user) + " 0 0 " + QByteArray::number(idle) + " 0 0 0 0 0 0\n");
        };
        const auto setPidStat = [&](int pid, quint64 utime, quint64 stime, quint64 startTime) {
            f.write(u"proc/%1/stat"_s.arg(pid),
                    QByteArray::number(pid) + " (editor) S" + QByteArray(" 0").repeated(10) + ' '
                        + QByteArray::number(utime) + ' ' + QByteArray::number(stime)
                        + QByteArray(" 0").repeated(6) + ' ' + QByteArray::number(startTime) + " 0\n");
        };

        f.write(u"proc/meminfo"_s, "MemTotal: 67108864 kB\nMemAvailable: 50000000 kB\n");
        f.app(u"editor"_s, 101, "Editor %1 %2 %%");
        f.pss(101, 262144);
        setProcStat(1000, 9000);
        setPidStat(101, 200, 50, 500);

        About::AboutWindow window(f.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view = window.findChild<QTreeView *>();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 2);

        // First sample has no prior baseline: placeholder shown, right-aligned.
        QCOMPARE(model->headerData(1, Qt::Horizontal, Qt::TextAlignmentRole).toInt(),
                 int(Qt::AlignRight | Qt::AlignVCenter));
        QCOMPARE(model->index(0, 1).data(Qt::TextAlignmentRole).toInt(),
                 int(Qt::AlignRight | Qt::AlignVCenter));
        QCOMPARE(model->index(0, 1).data().toString(), u"—"_s);
        QCOMPARE(model->index(1, 1).data().toString(), u"—"_s);
        QCOMPARE(model->index(0, 1).data(Qt::AccessibleTextRole).toString(), u"Unavailable"_s);

        // Advance counters for the next 2 s tick: deltaTotal=10000, deltaBusy=3500 (35.0%).
        // Editor: +1250 ticks -> 12.5%; System: 3500 - 1250 = 2250 -> 22.5%.
        setProcStat(4500, 15500);
        setPidStat(101, 1200, 300, 500);
        QTRY_COMPARE_WITH_TIMEOUT(model->index(0, 1).data().toString(), u"12.5%"_s, 4000);
        QCOMPARE(model->index(1, 1).data().toString(), u"22.5%"_s);
        QCOMPARE(model->index(0, 1).data(Qt::AccessibleTextRole).toString(), u"12.5% CPU"_s);
        QVERIFY(plainTooltip(model->index(0, 1).data(Qt::ToolTipRole).toString()).contains(u"12.5%"_s));
        QCOMPARE(plainTooltip(model->index(0, 1).data(Qt::ToolTipRole).toString()),
                 u"Editor %1 %2 %%: 12.5% of total CPU over the last 2 seconds."_s);
        QVERIFY(model->index(1, 1).data(Qt::ToolTipRole).toString().contains(u"system CPU"_s));

        // Sub-display change (+1254 / 10000 = 12.54%, still rounds to 12.5%;
        // System: (3504 - 1254) / 10000 = 22.5%) must not emit spurious dataChanged.
        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        setProcStat(8004, 21996);
        setPidStat(101, 2454, 300, 500);
        QTest::qWait(2400);
        QCOMPARE(model->index(0, 1).data().toString(), u"12.5%"_s);
        QCOMPARE(model->index(1, 1).data().toString(), u"22.5%"_s);
        QVERIFY(changes.isEmpty());
    }

    // KeePassXC and Bitwarden refuse their exact memory.
    void approximateMemory()
    {
        const QLocale previousLocale;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale::c());
        Fixture f;
        Window window(f.paths);
        using enum About::AppMemory::Estimate;
        const auto app = [](const QString &id, quint64 kib, About::AppMemory::Estimate estimate, int processes) {
            About::AppMemory row;
            row.id = id;
            row.name = id.isEmpty() ? u"zz system"_s : id; // The last row.
            row.kib = kib;
            row.estimate = estimate;
            for (int pid = 1; pid <= processes; ++pid)
                row.pids.insert(id + QString::number(pid));
            return row;
        };
        const auto show = [&](About::AppMemory::Estimate estimate, int processes, bool partial = false) {
            auto vault = app(u"vault"_s, 466124, estimate, processes);
            vault.partial = partial;
            auto system = app({}, 900000, vault.approximate() ? Part : None, 0);
            system.partial = partial;
            publishCloseRows(window, {app(u"editor"_s, 300000, None, 1), vault, system}, 64000000);
        };
        show(None, 2);
        auto *model = window.m_apps->model();
        const auto at = [&](int row, int column, int role = Qt::DisplayRole) { return plainTooltip(model->index(row, column).data(role).toString()); };
        const auto tip = [&](int row, int column = 2) { return at(row, column, Qt::ToolTipRole); };
        QCOMPARE(at(1, 0), u"vault"_s);
        QCOMPARE(at(1, 2), u"455.2 MB"_s);
        QCOMPARE(tip(1), QString());
        const auto system = tip(2);

        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        const auto changed = [&](int row, int column) {
            return std::ranges::any_of(changes, [&](const auto &change) {
                const auto from = change[0].toModelIndex(), to = change[1].toModelIndex();
                return from.row() <= row && row <= to.row() && from.column() <= column && column <= to.column();
            });
        };
        show(All, 2); // The same figure.
        QCOMPARE(at(1, 2), u"≈ 455.2 MB"_s);
        QCOMPARE(at(1, 2, Qt::AccessibleTextRole), u"approximately 455.2 MB"_s);
        QVERIFY(changed(1, 2) && changed(1, 3) && changed(2, 2));
        QVERIFY(!changed(1, 0) && !changed(2, 0));
        QVERIFY(!changed(0, 2));
        QVERIFY(tip(1).startsWith(u"vault: approximate."_s));
        QVERIFY(tip(1).contains(u"larger or smaller"_s));
        // Only the memory column explains it.
        QCOMPARE(tip(1, 0), u"vault"_s);
        QCOMPARE(tip(1, 3), u"approximately 0.7% of RAM"_s);
        QCOMPARE(at(1, 3, Qt::AccessibleTextRole), u"approximately 0.7% of RAM"_s);
        QCOMPARE(tip(0, 3), u"0.5% of RAM"_s);
        QCOMPARE(tip(2, 0), u"zz system"_s);
        const auto heading = model->headerData(2, Qt::Horizontal, Qt::ToolTipRole).toString();
        QVERIFY(heading.contains(u"≈"_s) && heading.contains(u"PSS"_s));
        QCOMPARE(at(0, 2), u"293.0 MB"_s);
        QCOMPARE(tip(0), QString());
        // The system's row is always an estimate, so it gets no mark.
        QCOMPARE(at(2, 2), u"878.9 MB"_s);
        QVERIFY(tip(2) != system && tip(2).startsWith(u"Estimated system memory."_s));

        changes.clear();
        show(All, 2);
        QVERIFY(changes.isEmpty());
        show(All, 1); // Only what it says changes.
        QVERIFY(changed(1, 2));
        QVERIFY(tip(1).contains(u"probably smaller"_s));
        QVERIFY(tip(1).contains(u"This application doesn't let others"_s));

        // Only some of the processes hide, like a small helper.
        changes.clear();
        show(Part, 3);
        QCOMPARE(at(1, 2), u"≈ 455.2 MB"_s);
        QVERIFY(changed(1, 2));
        QVERIFY(tip(1).startsWith(u"vault: approximate. Some of its processes don't let others"_s));
        QVERIFY(!tip(1).contains(u"This application"_s));
        changes.clear();
        show(Small, 3);
        QCOMPARE(at(1, 2), u"455.2 MB"_s);
        QCOMPARE(at(1, 2, Qt::AccessibleTextRole), QString());
        QVERIFY(changed(1, 2) && changed(2, 2));
        QCOMPARE(tip(1), u"vault: a small part of the memory is estimated, because some processes don't let others read it exactly."_s);
        QCOMPARE(tip(2), system);
        show(Small, 3, true);
        QVERIFY(tip(1).startsWith(u"vault: a small part"_s) && tip(1).endsWith(u"Some processes could not be measured."_s));

        show(All, 2, true);
        QVERIFY(tip(1).startsWith(u"vault: approximate."_s) && tip(1).endsWith(u"Some processes could not be measured."_s));
        QVERIFY(tip(2).contains(u"could not be measured"_s));
        QCOMPARE(tip(1, 0), u"vault"_s);
        show(None, 2, true);
        QCOMPARE(tip(1), u"vault: some processes could not be measured."_s);
        QCOMPARE(tip(1, 0), u"vault"_s);
        QCOMPARE(tip(1, 3), u"0.7% of RAM"_s);
        QCOMPARE(tip(2, 0), u"zz system"_s);
        show(All, 2, true);

        QLocale::setDefault(QLocale(QLocale::German));
        QEvent locale(QEvent::LocaleChange);
        QCoreApplication::sendEvent(qApp, &locale);
        QCOMPARE(at(1, 2), u"≈ 455,2 MB"_s);
        QLocale::setDefault(QLocale::c());
        QCoreApplication::sendEvent(qApp, &locale);
        show(None, 2);
        QCOMPARE(at(1, 2), u"455.2 MB"_s);
        QCOMPARE(tip(1), QString());
        QCOMPARE(tip(2), system);

        // The longest one fits, also with the sort arrow.
        window.m_apps->sortByColumn(2, Qt::DescendingOrder);
        QStyleOptionViewItem option;
        option.initFrom(window.m_apps);
        option.font = window.m_apps->font();
        option.fontMetrics = QFontMetrics(option.font);
        auto longest = app(u"vault"_s, 1048473, All, 2);
        publishCloseRows(window, {longest});
        QCOMPARE(at(0, 2), u"≈ 1023.9 MB"_s);
        const int width = window.m_apps->header()->sectionSize(2);
        QVERIFY(window.m_apps->itemDelegate()->sizeHint(option, model->index(0, 2)).width() <= width);
        // Styles need up to 24 pixels around it, as Breeze does with a large font.
        QVERIFY(window.m_apps->header()->fontMetrics().horizontalAdvance(at(0, 2)) + 24 <= width);
    }

    void headingsWithLargeFonts_data()
    {
        QTest::addColumn<int>("points");
        for (const int points : {10, 12, 14, 16})
            QTest::addRow("%d", points) << points;
    }

    // Each heading needs room for the sort arrow. The share has none, because a
    // click on it changes between RAM and CPU.
    void headingsWithLargeFonts()
    {
        QFETCH(int, points);
        const auto font = QApplication::font();
        const auto restore = qScopeGuard([&] { QApplication::setFont(font); });
        auto large = font;
        large.setPointSize(points);
        QApplication::setFont(large);
        Fixture f;
        Window window(f.paths);
        publishCloseRows(window, {closeRow(u"editor"_s, {1})});
        auto *header = window.m_apps->header();
        QVERIFY(!header->highlightSections()); // Never bold.
        const int margin = 2 * header->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
        for (const bool narrow : {true, false}) {
            window.resize(narrow ? window.minimumWidth() : 1600, 600);
            for (int toggles = 0; toggles < 2; ++toggles) {
                QCoreApplication::processEvents();
                for (int col = 0; col < header->count(); ++col) {
                    const auto text = header->model()->headerData(col, Qt::Horizontal).toString();
                    const int needed = col == 3 ? header->fontMetrics().horizontalAdvance(text) + margin : header->sectionSizeHint(col);
                    QVERIFY2(header->sectionSize(col) >= needed, qPrintable(u"%1: %2 of %3"_s.arg(text).arg(header->sectionSize(col)).arg(needed)));
                }
                window.toggleShareMetric();
            }
        }
    }

    void shareBarToggle()
    {
        const QLocale previousLocale;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale::c());
        Fixture f;
        const auto setProcStat = [&](quint64 user, quint64 idle) {
            f.write(u"proc/stat"_s,
                    "cpu  " + QByteArray::number(user) + " 0 0 " + QByteArray::number(idle) + " 0 0 0 0 0 0\n");
        };
        const auto setPidStat = [&](int pid, quint64 utime, quint64 stime, quint64 startTime) {
            f.write(u"proc/%1/stat"_s.arg(pid),
                    QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10) + ' '
                        + QByteArray::number(utime) + ' ' + QByteArray::number(stime)
                        + QByteArray(" 0").repeated(6) + ' ' + QByteArray::number(startTime) + " 0\n");
        };

        f.write(u"proc/meminfo"_s, "MemTotal: 1000000 kB\nMemAvailable: 400000 kB\n");
        f.app(u"editor"_s, 101, "Editor");
        f.pss(101, 500000); // 50.0% of RAM
        f.app(u"idle"_s, 102, "Idle App");
        f.pss(102, 100000); // 10.0% of RAM
        setProcStat(1000, 9000);
        setPidStat(101, 200, 50, 500);
        setPidStat(102, 100, 0, 501);

        About::AboutWindow window(f.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QAction *shareToggle = window.m_toggleShareMetric;
        QVERIFY(!window.m_settingsMenu);
        QCOMPARE(shareToggle->text(), u"Show Share of CPU"_s);

        auto *view = window.findChild<QTreeView *>();
        auto *header = view->header();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 3);

        // Default mode: Share of RAM.
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of RAM"_s);
        QVERIFY(model->headerData(3, Qt::Horizontal, Qt::ToolTipRole).toString().contains(u"RAM"_s));
        QCOMPARE(model->index(0, 3).data(Qt::UserRole).toDouble(), 0.5);
        QCOMPARE(model->index(0, 3).data(Qt::AccessibleTextRole).toString(), u"50.0% of RAM"_s);
        QCOMPARE(model->index(0, 3).data(Qt::ToolTipRole).toString(), u"50.0% of RAM"_s);

        const int col0 = header->sectionSize(0);
        const int col1 = header->sectionSize(1);
        const int col2 = header->sectionSize(2);
        const int col3 = header->sectionSize(3);
        const int minW = window.minimumWidth();

        // Switch to Share of CPU before the first delta arrives.
        QSignalSpy headerSpy(model, &QAbstractItemModel::headerDataChanged);
        QVERIFY(!window.m_settingsMenu);
        QTest::mouseClick(header->viewport(), Qt::LeftButton, {},
                          QPoint(header->sectionViewportPosition(3) + 5, header->height() / 2));
        QVERIFY(!window.m_settingsMenu);
        QCOMPARE(shareToggle->text(), u"Show Share of RAM"_s);
        QCOMPARE(headerSpy.size(), 1);
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of CPU"_s);
        QVERIFY(model->headerData(3, Qt::Horizontal, Qt::ToolTipRole).toString().contains(u"CPU"_s));
        QVERIFY(!model->index(0, 3).data(Qt::UserRole).isValid());
        QCOMPARE(model->index(0, 3).data(Qt::AccessibleTextRole).toString(), u"Unavailable"_s);
        // Column widths and minimum width stay stable across toggles.
        QCOMPARE(header->sectionSize(0), col0);
        QCOMPARE(header->sectionSize(1), col1);
        QCOMPARE(header->sectionSize(2), col2);
        QCOMPARE(header->sectionSize(3), col3);
        QCOMPARE(window.minimumWidth(), minW);

        // Next 2 s sample: deltaTotal=10000, deltaBusy=3500.
        // Editor: +1250 -> 12.5% (0.125); Idle App: +0 -> 0.0% (0.0); System: 22.5% (0.225).
        setProcStat(4500, 15500);
        setPidStat(101, 1200, 300, 500);
        setPidStat(102, 100, 0, 501);
        QTRY_COMPARE_WITH_TIMEOUT(model->index(0, 3).data(Qt::AccessibleTextRole).toString(), u"12.5% of CPU"_s, 4000);
        QCOMPARE(model->index(0, 3).data(Qt::UserRole).toDouble(), 0.125);
        QCOMPARE(model->index(0, 3).data(Qt::ToolTipRole).toString(), u"12.5% of CPU"_s);
        QVERIFY(model->index(1, 3).data(Qt::UserRole).isValid());
        QCOMPARE(model->index(1, 3).data(Qt::UserRole).toDouble(), 0.0);
        QCOMPARE(model->index(1, 3).data(Qt::AccessibleTextRole).toString(), u"0.0% of CPU"_s);
        QCOMPARE(model->index(2, 3).data(Qt::UserRole).toDouble(), 0.225);
        QCOMPARE(model->index(2, 3).data(Qt::AccessibleTextRole).toString(), u"22.5% of CPU"_s);
        QVERIFY(model->index(2, 1).data(Qt::ToolTipRole).toString().contains(u"Small amounts can show as 0%"_s));
        const auto systemShareTip = model->index(2, 3).data(Qt::ToolTipRole).toString();
        QVERIFY(systemShareTip.contains(u"22.5% of CPU"_s));
        QVERIFY(systemShareTip.contains(u"Small amounts can show as 0%"_s));

        // Sub-display CPU noise (+1254 / 10000 = 12.54%, still 12.5%) emits no dataChanged.
        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        setProcStat(8004, 21996);
        setPidStat(101, 2454, 300, 500);
        setPidStat(102, 100, 0, 501);
        QTest::qWait(2400);
        QVERIFY(changes.isEmpty());

        const auto changeLocale = [](const QLocale &locale) {
            QLocale::setDefault(locale);
            QEvent event(QEvent::LocaleChange);
            QCoreApplication::sendEvent(qApp, &event);
        };
        const auto notifiedShareText = [&] {
            for (const auto &change : changes) {
                const auto first = change[0].value<QModelIndex>();
                const auto last = change[1].value<QModelIndex>();
                const auto roles = change[2].value<QList<int>>();
                if (first.column() <= 3 && last.column() >= 3 && first.row() == 0 && last.row() == 2
                    && roles.contains(Qt::ToolTipRole) && roles.contains(Qt::AccessibleTextRole)) {
                    return true;
                }
            }
            return false;
        };
        changeLocale(QLocale(QLocale::German));
        QVERIFY(notifiedShareText());
        QCOMPARE(model->index(0, 3).data(Qt::AccessibleTextRole).toString(), u"12,5% of CPU"_s);
        QCOMPARE(model->index(0, 3).data(Qt::ToolTipRole).toString(), u"12,5% of CPU"_s);
        changeLocale(QLocale::c());

        // Both directions are available from the real Settings popup.
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        for (const auto &mode : {u"RAM"_s, u"CPU"_s, u"RAM"_s}) {
            QTest::mouseClick(gear, Qt::LeftButton);
            QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
            auto *menu = window.m_settingsMenu;
            QCOMPARE(menu->actions()[3], shareToggle);
            QCOMPARE(shareToggle->text(), u"Show Share of "_s + mode);
            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(shareToggle).center());
            QTRY_VERIFY(!menu->isVisible());
            QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of "_s + mode);
        }
        QCOMPARE(shareToggle->text(), u"Show Share of CPU"_s);
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of RAM"_s);
        QCOMPARE(model->index(0, 3).data(Qt::UserRole).toDouble(), 0.5);
        QCOMPARE(model->index(0, 3).data(Qt::AccessibleTextRole).toString(), u"50.0% of RAM"_s);
        changes.clear();
        changeLocale(QLocale(QLocale::German));
        QVERIFY(notifiedShareText());
        QCOMPARE(model->index(0, 3).data(Qt::AccessibleTextRole).toString(), u"50,0% of RAM"_s);
        QCOMPARE(model->index(0, 3).data(Qt::ToolTipRole).toString(), u"50,0% of RAM"_s);
    }

    void tableSorting()
    {
        const QLocale previousLocale;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale::c());
        Fixture f;
        const auto setProcStat = [&](quint64 user, quint64 idle) {
            f.write(u"proc/stat"_s,
                    "cpu  " + QByteArray::number(user) + " 0 0 " + QByteArray::number(idle) + " 0 0 0 0 0 0\n");
        };
        const auto setPidStat = [&](int pid, quint64 utime, quint64 startTime) {
            f.write(u"proc/%1/stat"_s.arg(pid),
                    QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10) + ' '
                        + QByteArray::number(utime) + " 0" + QByteArray(" 0").repeated(6) + ' '
                        + QByteArray::number(startTime) + " 0\n");
        };
        f.write(u"proc/meminfo"_s, "MemTotal: 1000000 kB\nMemAvailable: 400000 kB\n");
        // Byte order would put "Banana" before "apple"; the sort must not.
        f.app(u"apple"_s, 101, "apple");
        f.pss(101, 100000);
        f.app(u"banana"_s, 102, "Banana");
        f.pss(102, 300000);
        f.app(u"cherry"_s, 103, "cherry");
        f.pss(103, 200000);
        setProcStat(1000, 9000);
        setPidStat(101, 100, 500);
        setPidStat(102, 100, 501);
        setPidStat(103, 100, 502);

        About::AboutWindow window(f.paths);
        window.resize(window.width(), 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view = window.findChild<QTreeView *>();
        auto *header = view->header();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 4);
        const QStringList apps{u"apple"_s, u"Banana"_s, u"cherry"_s};
        const auto order = [&] {
            QStringList names;
            for (int row = 0; row < model->rowCount(); ++row) {
                const auto name = model->index(row, 0).data().toString();
                if (apps.contains(name)) {
                    names.append(name);
                }
            }
            return names;
        };
        const auto click = [&](int section) { Q_EMIT header->sectionClicked(section); };

        // Default: Application A-Z, case-insensitive.
        QVERIFY(header->isSortIndicatorShown());
        QCOMPARE(header->sortIndicatorSection(), 0);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"apple"_s, u"Banana"_s, u"cherry"_s}));
        click(0); // Z-A
        QCOMPARE(header->sortIndicatorOrder(), Qt::DescendingOrder);
        QCOMPARE(order(), (QStringList{u"cherry"_s, u"Banana"_s, u"apple"_s}));

        // Memory: highest first, then lowest first.
        click(2);
        QCOMPARE(header->sortIndicatorSection(), 2);
        QCOMPARE(header->sortIndicatorOrder(), Qt::DescendingOrder);
        QCOMPARE(order(), (QStringList{u"Banana"_s, u"cherry"_s, u"apple"_s}));
        click(2);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"apple"_s, u"cherry"_s, u"Banana"_s}));

        // The selection follows its application through a re-sort.
        const auto selectedName = [&] {
            const auto rows = view->selectionModel()->selectedRows();
            return rows.isEmpty() ? QString() : rows.front().data().toString();
        };
        for (int row = 0; row < model->rowCount(); ++row) {
            if (model->index(row, 0).data().toString() == u"Banana"_s) {
                view->setCurrentIndex(model->index(row, 0));
            }
        }
        QCOMPARE(selectedName(), u"Banana"_s);

        // CPU: before the first delta every row is "—" (name order); then
        // highest first, and lowest first on a second click.
        click(1);
        QCOMPARE(header->sortIndicatorSection(), 1);
        QCOMPARE(header->sortIndicatorOrder(), Qt::DescendingOrder);
        QCOMPARE(selectedName(), u"Banana"_s);
        setProcStat(2000, 18000);       // 10,000 ticks
        setPidStat(101, 150, 500);      // apple +50  -> 0.5%
        setPidStat(102, 600, 501);      // Banana +500 -> 5.0%
        setPidStat(103, 300, 502);      // cherry +200 -> 2.0%
        QTRY_COMPARE_WITH_TIMEOUT(order(), (QStringList{u"Banana"_s, u"cherry"_s, u"apple"_s}), 4000);
        QCOMPARE(selectedName(), u"Banana"_s);
        click(1);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"apple"_s, u"cherry"_s, u"Banana"_s}));
        QCOMPARE(selectedName(), u"Banana"_s);

        // Share heading: switches RAM <-> CPU, keeps the sort and indicator,
        // and keeps the Settings action in step before its menu is created.
        QVERIFY(!window.m_settingsMenu);
        QAction *shareToggle = window.m_toggleShareMetric;
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of RAM"_s);
        QVERIFY(model->headerData(3, Qt::Horizontal, Qt::ToolTipRole).toString().contains(u"Click"_s));
        click(3);
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of CPU"_s);
        QCOMPARE(shareToggle->text(), u"Show Share of RAM"_s);
        QCOMPARE(header->sortIndicatorSection(), 1);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"apple"_s, u"cherry"_s, u"Banana"_s}));
        click(3);
        QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), u"Share of RAM"_s);
        QCOMPARE(shareToggle->text(), u"Show Share of CPU"_s);
        QCOMPARE(header->sortIndicatorSection(), 1);
    }

    void tableSortingEdges()
    {
        // #41: real header clicks, rows without values in both directions,
        // equal-value ties, re-sorting on a locale change. #43: sortable
        // columns leave room for the sort arrow with a long translated heading.
        class LongHeadings : public QTranslator {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                if (QByteArrayView(context) != "QAbstractTableModel") {
                    return {};
                }
                const QByteArrayView text(source);
                if (text == "CPU") {
                    return u"Processor usage over the last interval"_s;
                }
                if (text == "Memory") {
                    return u"Proportional memory in use"_s;
                }
                return {};
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto removeTranslator = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        const QLocale previousLocale;
        const auto restoreLocale = qScopeGuard([&] { QLocale::setDefault(previousLocale); });
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));

        Fixture f;
        const auto setProcStat = [&](quint64 user, quint64 idle) {
            f.write(u"proc/stat"_s,
                    "cpu  " + QByteArray::number(user) + " 0 0 " + QByteArray::number(idle) + " 0 0 0 0 0 0\n");
        };
        const auto setPidStat = [&](int pid, quint64 utime, quint64 startTime) {
            f.write(u"proc/%1/stat"_s.arg(pid),
                    QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10) + ' '
                        + QByteArray::number(utime) + " 0" + QByteArray(" 0").repeated(6) + ' '
                        + QByteArray::number(startTime) + " 0\n");
        };
        f.write(u"proc/meminfo"_s, "MemTotal: 1000000 kB\nMemAvailable: 300000 kB\n");
        f.app(u"zebra"_s, 201, "Zebra");
        f.pss(201, 300000);
        f.app(u"apple"_s, 202, "Äpple");
        f.pss(202, 200000);
        f.app(u"kiwi"_s, 204, "Kiwi");
        f.pss(204, 100000);
        // Mango runs but can't be measured: no PSS, no stat ("Unavailable", "—").
        f.app(u"mango"_s, 203, "Mango");
        f.write(u"proc/203/status"_s, "Name:\tmango\n");
        setProcStat(1000, 9000);
        setPidStat(201, 100, 500);
        setPidStat(202, 100, 501);
        setPidStat(204, 100, 502);

        About::AboutWindow window(f.paths);
        window.resize(window.width(), 700);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view = window.findChild<QTreeView *>();
        auto *header = view->header();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 5);
        const QStringList apps{u"Zebra"_s, u"Äpple"_s, u"Kiwi"_s, u"Mango"_s};
        const auto order = [&] {
            QStringList names;
            for (int row = 0; row < model->rowCount(); ++row) {
                const auto name = model->index(row, 0).data().toString();
                if (apps.contains(name)) {
                    names.append(name);
                }
            }
            return names;
        };
        const auto click = [&](int section) {
            const QPoint point(header->sectionViewportPosition(section) + header->sectionSize(section) / 2,
                               header->height() / 2);
            QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        };
        const auto selectedName = [&] {
            const auto rows = view->selectionModel()->selectedRows();
            return rows.isEmpty() ? QString() : rows.front().data().toString();
        };
        const auto select = [&](const QString &name) {
            for (int row = 0; row < model->rowCount(); ++row) {
                if (model->index(row, 0).data().toString() == name) {
                    view->setCurrentIndex(model->index(row, 0));
                }
            }
        };

        // German collation puts Ä with A.
        QCOMPARE(order(), (QStringList{u"Äpple"_s, u"Kiwi"_s, u"Mango"_s, u"Zebra"_s}));
        select(u"Äpple"_s);

        // A locale change re-sorts (Swedish puts Ä after Z) and keeps selection.
        QLocale::setDefault(QLocale(QLocale::Swedish, QLocale::Sweden));
        QEvent localeChange(QEvent::LocaleChange);
        QCoreApplication::sendEvent(qApp, &localeChange);
        QCOMPARE(order(), (QStringList{u"Kiwi"_s, u"Mango"_s, u"Zebra"_s, u"Äpple"_s}));
        QCOMPARE(selectedName(), u"Äpple"_s);

        // Memory by real clicks: highest first, then lowest; Mango last both times.
        click(2);
        QCOMPARE(header->sortIndicatorSection(), 2);
        QCOMPARE(header->sortIndicatorOrder(), Qt::DescendingOrder);
        QCOMPARE(order(), (QStringList{u"Zebra"_s, u"Äpple"_s, u"Kiwi"_s, u"Mango"_s}));
        QTRY_VERIFY(header->sectionSize(2) >= header->sectionSizeHint(2));
        click(2);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"Kiwi"_s, u"Äpple"_s, u"Zebra"_s, u"Mango"_s}));

        // CPU: Zebra and Kiwi tie at 3.0%; ties stay in name order in both
        // directions; Mango ("—") stays last.
        click(1);
        QCOMPARE(header->sortIndicatorSection(), 1);
        QCOMPARE(header->sortIndicatorOrder(), Qt::DescendingOrder);
        QTRY_VERIFY(header->sectionSize(1) >= header->sectionSizeHint(1));
        setProcStat(2000, 18000);
        setPidStat(201, 400, 500); // Zebra +300 -> 3.0%
        setPidStat(202, 200, 501); // Äpple +100 -> 1.0%
        setPidStat(204, 400, 502); // Kiwi  +300 -> 3.0%
        QTRY_COMPARE_WITH_TIMEOUT(order(), (QStringList{u"Kiwi"_s, u"Zebra"_s, u"Äpple"_s, u"Mango"_s}), 4000);
        QCOMPARE(model->index(0, 1).data().toString().isEmpty(), false);
        click(1);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"Äpple"_s, u"Kiwi"_s, u"Zebra"_s, u"Mango"_s}));
        QCOMPARE(selectedName(), u"Äpple"_s);

        // A real click on Share switches it and leaves the CPU sort and arrow alone.
        click(3);
        QCOMPARE(header->sortIndicatorSection(), 1);
        QCOMPARE(header->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{u"Äpple"_s, u"Kiwi"_s, u"Zebra"_s, u"Mango"_s}));
        QVERIFY(header->sectionSize(1) >= header->sectionSizeHint(1));
    }

    void translatedShareColumnWidths()
    {
        class TableTranslator : public QTranslator {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                const QByteArrayView text(source);
                if (QByteArrayView(context) != "QAbstractTableModel") {
                    if (text == "Show Share of RAM")
                        return u"Show the share of all available system memory"_s;
                    if (text == "Show Share of CPU")
                        return u"Show the share of total processor capacity"_s;
                    return {};
                }
                if (text == "Share of RAM") {
                    return u"Share of all available system memory"_s;
                }
                if (text == "Share of CPU") {
                    return u"Share of total capacity across all online processors"_s;
                }
                if (text == "Unavailable") {
                    return u"Memory value currently unavailable"_s;
                }
                return {};
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto removeTranslator = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });

        Fixture fixture;
        About::AboutWindow window(fixture.paths);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view = window.findChild<QTreeView *>();
        auto *header = view->header();
        const QFontMetrics metrics(header->font());
        const auto headingWidth = [&] {
            return metrics.horizontalAdvance(view->model()->headerData(3, Qt::Horizontal).toString()) + 24;
        };
        QTRY_VERIFY(header->sectionSize(3) >= headingWidth());
        QTRY_VERIFY(header->sectionSize(2) >= metrics.horizontalAdvance(u"Memory value currently unavailable"_s) + 24);
        const auto shareWidth = header->sectionSize(3);
        const auto minimumWidth = window.minimumWidth();
        QVERIFY(!window.m_settingsMenu);
        QTest::mouseClick(header->viewport(), Qt::LeftButton, {},
                          QPoint(header->sectionViewportPosition(3) + 5, header->height() / 2));
        QCOMPARE(view->model()->headerData(3, Qt::Horizontal).toString(),
                 u"Share of total capacity across all online processors"_s);
        QVERIFY(header->sectionSize(3) >= headingWidth());
        QCOMPARE(header->sectionSize(3), shareWidth);
        QCOMPARE(window.minimumWidth(), minimumWidth);
        QCOMPARE(window.m_toggleShareMetric->text(), u"Show the share of all available system memory"_s);
        auto *gear = window.findChild<QToolButton *>(u"navigationSettings"_s);
        QTest::mouseClick(gear, Qt::LeftButton);
        QTRY_VERIFY(window.m_settingsMenu && window.m_settingsMenu->isVisible());
        auto *menu = window.m_settingsMenu;
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(window.m_toggleShareMetric).center());
        QCOMPARE(window.m_toggleShareMetric->text(), u"Show the share of total processor capacity"_s);
        QCOMPARE(view->model()->headerData(3, Qt::Horizontal).toString(), u"Share of all available system memory"_s);
        QCOMPARE(header->sectionSize(3), shareWidth);
    }
};

static bool isSingleUnprivilegedRootMap(const char *path)
{
    std::ifstream map(path);
    unsigned long inner = 1, outer = 0, count = 0;
    std::string extra;
    return (map >> inner >> outer >> count) && !(map >> extra) && inner == 0 && outer > 0 && count == 1;
}

static bool enforceTestIsolation(int argc, char **argv)
{
    if (::prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) != 0)
        return false;
    // endTaskPidReuse() re-execs ONLY itself inside an unprivileged --user
    // --map-root-user --pid namespace so it can write ns_last_pid safely.
    if (argc == 4 && std::string_view(argv[1]) == "endTaskPidReuse"
        && std::string_view(argv[2]) == "-platform" && std::string_view(argv[3]) == "offscreen"
        && qEnvironmentVariableIsSet("PTM_TEST_OUTER_PID_NAMESPACE") && ::getpid() == 1
        && isSingleUnprivilegedRootMap("/proc/self/uid_map")
        && isSingleUnprivilegedRootMap("/proc/self/gid_map"))
        return true;
    if (::geteuid() == 0)
        return false;
    std::ifstream status("/proc/self/status");
    unsigned fields = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("CapEff:") || line.starts_with("CapPrm:") || line.starts_with("CapAmb:")) {
            if (line.substr(7).find_first_not_of("0\t ") != std::string::npos)
                return false;
            ++fields;
        }
    }
    return fields == 3;
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--locked-child") == 0) {
        if (prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) != 0 || write(STDOUT_FILENO, "ready\n", 6) != 6)
            return 2;
        for (;;)
            pause();
    }
    if (argc == 2 && std::strcmp(argv[1], "--hide-later") == 0) {
        char byte;
        if (write(STDOUT_FILENO, "ready\n", 6) != 6 || read(STDIN_FILENO, &byte, 1) != 1 || prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) != 0)
            return 2;
        for (;;)
            pause();
    }
    if (!enforceTestIsolation(argc, argv))
        return 1;
    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi, true);
    AboutWindowTest tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "aboutwindow-test.moc"
