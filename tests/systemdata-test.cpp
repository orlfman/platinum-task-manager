// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "systemdata.h"
#include "cpudata.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <fcntl.h>
#include <poll.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace About;

namespace
{
struct Fixture {
    QTemporaryDir dir;
    SystemPaths paths;

    Fixture()
        : paths{dir.path(), {dir.filePath(u"user-data"_s), dir.filePath(u"usr/share"_s)}, {u"KDE"_s}, getuid(), {}}
    {
    }

    void file(const QString &path, const QByteArray &bytes)
    {
        QFile output(dir.filePath(path));
        QVERIFY(QDir().mkpath(QFileInfo(output).absolutePath()));
        QVERIFY(output.open(QIODevice::WriteOnly));
        QCOMPARE(output.write(bytes), bytes.size());
    }

    void desktop(const QString &id, const QByteArray &name, const QByteArray &extra = {},
                 const QString &dataDir = u"usr/share"_s)
    {
        file(dataDir + u"/applications/"_s + id + u".desktop"_s,
             "[Desktop Entry]\nType=Application\nName=" + name + "\nIcon=test-app\n" + extra);
    }

    void pss(int pid, int kib)
    {
        file(u"proc/%1/smaps_rollup"_s.arg(pid),
             "Rss: 100000 kB\nPss: " + QByteArray::number(kib) + " kB\nPss_File: 90 kB\n");
    }

    void cgroup(const QString &unit, const QByteArray &pids)
    {
        file(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cgroup.procs"_s
                 .arg(paths.uid).arg(unit), pids);
    }

    void proc(int pid, int ppid, const QString &exe, const QByteArray &name = "test")
    {
        const auto root = u"proc/%1/"_s.arg(pid);
        file(root + u"stat"_s, QByteArray::number(pid) + " (" + name + ") S " + QByteArray::number(ppid) + " 0 0\n");
        QVERIFY(QFile::link(exe, dir.filePath(root + u"exe"_s)));
    }
};

const QByteArray SwapHeader = "Filename\tType\tSize\tUsed\tPriority\n";
}

class SystemDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void distro_data();
    void distro();
    void swaps_data();
    void swaps();
    void systemdApps();
    void processFallback();
    void systemdAppInventory();
    void launcherPrefixes_data();
    void launcherPrefixes();
    void splitApplication();
    void appPssCadence();
    void sharedExecutableAttribution();
    void excludesDbusSubtree_data();
    void excludesDbusSubtree();
    void zombieAndCache();
    void directoryCacheAndParser();
    void launcherMetadataChanges_data();
    void launcherMetadataChanges();
    void desktopLinkTargets_data();
    void desktopLinkTargets();
    void cancelVersion();
    void unavailableMemory();
    void plasmaFallback();
    void cpuModel();
    void cpuTopology();
    void cpuTopologyDetails();
    void favoredCores();
    void gpusAndNames();
    void gpuNoWakeSentinels();
    void appCpuDeltaAndSystem_data();
    void appCpuDeltaAndSystem();
    void appCpuEdgeCases();
    void appCpuScopeAccounting();
    void appCpuSampleBeforePss_data();
    void appCpuSampleBeforePss();
};

void SystemDataTest::appPssCadence()
{
    using Mode = MemoryCollector::PssMode;
    Fixture fixture;
    const auto setAvailable = [&](int kib) {
        fixture.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: " + QByteArray::number(kib) + " kB\n");
    };
    const auto setStart = [&](int pid, int start) {
        fixture.file(u"proc/%1/stat"_s.arg(pid), QByteArray::number(pid) + " (test ) process) S"
                     + QByteArray(" 0").repeated(18) + ' ' + QByteArray::number(start) + " 0\n");
    };
    setAvailable(500);
    fixture.desktop(u"editor"_s, "Editor");
    fixture.cgroup(u"app-editor-123.scope"_s, "42\n");
    setStart(42, 101);
    fixture.pss(42, 100);
    MemoryCollector collector(fixture.paths);
    const auto check = [&](Mode mode, int appKib, int systemKib) {
        const auto result = collector.read(u"System"_s, {}, mode);
        QCOMPARE(result.apps.size(), 2);
        QCOMPARE(result.apps[0].id, u"editor"_s);
        QCOMPARE(result.apps[0].kib, std::optional<quint64>(appKib));
        QCOMPARE(result.apps[1].kib, std::optional<quint64>(systemKib));
        QVERIFY(!result.apps[0].partial);
    };
    check(Mode::Refresh, 100, 490);
    fixture.pss(42, 150);
    setAvailable(450);
    check(Mode::Scheduled, 100, 540);
    check(Mode::Scheduled, 150, 490);

    setStart(42, 201); // A replacement process has the same PID.
    fixture.pss(42, 225);
    check(Mode::Scheduled, 225, 415);
    fixture.cgroup(u"app-editor-123.scope"_s, "42\n43\n");
    setStart(43, 301);
    fixture.pss(42, 320);
    fixture.pss(43, 100);
    check(Mode::Scheduled, 420, 310);

    fixture.pss(43, 120);
    check(Mode::Refresh, 440, 290); // An exposed window starts with fresh PSS.
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/43/smaps_rollup"_s)));
    const auto partial = collector.read(u"System"_s, {}, Mode::Scheduled);
    QCOMPARE(partial.apps.size(), 2);
    QCOMPARE(partial.apps[0].kib, std::optional<quint64>(320));
    QVERIFY(partial.apps[0].partial);
    QVERIFY(partial.apps[1].partial);

    fixture.pss(43, 110);
    check(Mode::Scheduled, 430, 300); // Partial samples never seed the cache.
    fixture.cgroup(u"app-editor-123.scope"_s, "42\n");
    fixture.pss(42, 190);
    check(Mode::Scheduled, 190, 450);
}

void SystemDataTest::distro_data()
{
    QTest::addColumn<QByteArray>("release");
    QTest::addColumn<QString>("expectedBanner");
    QTest::addColumn<QString>("expectedPretty");
    QTest::newRow("Fedora") << QByteArray("NAME=\"Fedora Linux\"\nVERSION_ID=43\nPRETTY_NAME=\"Fedora Linux 43 (KDE)\"\n")
                           << u"Fedora Linux 43"_s << u"Fedora Linux 43 (KDE)"_s;
    QTest::newRow("already-versioned") << QByteArray("NAME=\"Fedora Linux 43 (KDE)\"\nVERSION_ID=43\nPRETTY_NAME=Fedora\n")
                                      << u"Fedora Linux 43 (KDE)"_s << u"Fedora"_s;
    QTest::newRow("Ubuntu") << QByteArray("NAME=Ubuntu\nVERSION_ID=\"26.04\"\nPRETTY_NAME=\"Ubuntu 26.04 LTS\"\n")
                           << u"Ubuntu 26.04"_s << u"Ubuntu 26.04 LTS"_s;
    QTest::newRow("Debian") << QByteArray("NAME=\"Debian GNU/Linux\"\nVERSION_ID=13\nPRETTY_NAME=\"Debian GNU/Linux 13\"\n")
                           << u"Debian GNU/Linux 13"_s << u"Debian GNU/Linux 13"_s;
    QTest::newRow("Arch") << QByteArray("NAME=\"Arch Linux\"\nPRETTY_NAME=\"Arch Linux\"\n")
                         << u"Arch Linux"_s << u"Arch Linux"_s;
    QTest::newRow("CachyOS") << QByteArray("NAME=\"CachyOS Linux\"\nVERSION_ID=2026\nBUILD_ID=rolling\nPRETTY_NAME=CachyOS\n")
                            << u"CachyOS Linux"_s << u"CachyOS"_s;
    QTest::newRow("Tumbleweed") << QByteArray("NAME=\"openSUSE Tumbleweed\"\nVERSION_ID=20261120\nPRETTY_NAME=\"openSUSE Tumbleweed\"\n")
                               << u"openSUSE Tumbleweed"_s << u"openSUSE Tumbleweed"_s;
    QTest::newRow("NixOS") << QByteArray("NAME=NixOS\nVERSION_ID=\"26.05\"\nPRETTY_NAME=\"NixOS 26.05 (Yarara)\"\n")
                          << u"NixOS 26.05"_s << u"NixOS 26.05 (Yarara)"_s;
    QTest::newRow("Alpine") << QByteArray("NAME=\"Alpine Linux\"\nVERSION_ID=3.24.0\nPRETTY_NAME=\"Alpine Linux v3.24\"\n")
                           << u"Alpine Linux 3.24.0"_s << u"Alpine Linux v3.24"_s;
    QTest::newRow("escaped") << QByteArray("NAME=\"Example \\\"Edition\\\"\"\nPRETTY_NAME='Example Linux'\n")
                            << u"Example \"Edition\""_s << u"Example Linux"_s;
}

void SystemDataTest::distro()
{
    QFETCH(QByteArray, release);
    QFETCH(QString, expectedBanner);
    QFETCH(QString, expectedPretty);
    Fixture fixture;
    fixture.file(u"usr/lib/os-release"_s, release);
    fixture.file(u"proc/sys/kernel/osrelease"_s, "7.0.1-test\n");
    fixture.file(u"usr/share/wayland-sessions/plasma.desktop"_s,
                 "[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n");
    const auto result = readMachineInfo(fixture.paths);
    QCOMPARE(result.bannerName, expectedBanner);
    QCOMPARE(result.prettyName, expectedPretty);
    QCOMPARE(result.kernelRelease, u"7.0.1-test"_s);
    QCOMPARE(result.plasmaVersion, u"6.8.3"_s);
    fixture.file(u"etc/os-release"_s, "NAME=Local\nPRETTY_NAME=Local\n");
    QCOMPARE(readMachineInfo(fixture.paths).bannerName, u"Local"_s);
}

void SystemDataTest::swaps_data()
{
    QTest::addColumn<QByteArray>("contents");
    QTest::addColumn<QString>("firstPath");
    QTest::addColumn<int>("count");
    QTest::newRow("empty") << QByteArray() << QString() << 0;
    QTest::newRow("zram") << QByteArray("/dev/zram0 partition 1024 0 10\n") << u"/dev/zram0"_s << 1;
    QTest::newRow("partition") << QByteArray("/dev/nvme0n1p2 partition 1024 0 -2\n") << u"/dev/nvme0n1p2"_s << 1;
    QTest::newRow("file") << QByteArray("/var/swap\\040file file 1024 0 -2\n") << u"/var/swap file"_s << 1;
    QTest::newRow("non-octal") << QByteArray("/var/swap\\+40file file 1024 0 -2\n") << u"/var/swap\\+40file"_s << 1;
    QTest::newRow("multiple") << QByteArray("/dev/zram0 partition 1024 0 10\n/swapfile file 1024 0 -2\n")
                             << u"/dev/zram0"_s << 2;
    QTest::newRow("malformed") << QByteArray("/swapfile file ? 0 -2\n") << QString() << -1;
}

void SystemDataTest::swaps()
{
    QFETCH(QByteArray, contents);
    QFETCH(QString, firstPath);
    QFETCH(int, count);
    Fixture fixture;
    fixture.file(u"proc/swaps"_s, SwapHeader + contents);
    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    if (count < 0) {
        QVERIFY(!memory.swaps);
        return;
    }
    QVERIFY(memory.swaps);
    QCOMPARE(memory.swaps->size(), count);
    if (count > 0) {
        QCOMPARE(memory.swaps->front().path, firstPath);
        QCOMPARE(memory.swaps->front().kib, 1024);
    }
}

void SystemDataTest::systemdApps()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"my-browser"_s, "Browser");
    fixture.desktop(u"org.example.Paint"_s, "Paint");
    fixture.desktop(u"book_reader"_s, "Book Reader");
    fixture.desktop(u"folder/tool"_s, "Tool");
    fixture.desktop(u"hidden"_s, "Hidden", "Hidden=true\n", u"user-data"_s);
    fixture.desktop(u"hidden"_s, "Overridden");
    fixture.desktop(u"gnome-only"_s, "Gnome only", "OnlyShowIn=GNOME;\n");
    fixture.desktop(u"excluded"_s, "Excluded", "NoDisplay=true\n");
    fixture.desktop(u"dbus-example"_s, "D-Bus helper");
    fixture.desktop(u"autostart"_s, "Autostart");
    fixture.cgroup(u"app-my\\x2dbrowser@uuid.service"_s, "101\n102\n");
    fixture.cgroup(u"app-my\\x2dbrowser-550e8400-e29b-41d4-a716-446655440000.scope"_s, "101\n0\nlost\n");
    fixture.cgroup(u"app-my\\x2dbrowser-550e8400-e29b-41d4-a716-446655440000.scope/child"_s, "103\n999\n");
    fixture.cgroup(u"app-flatpak-org.example.Paint-7.scope"_s, "104\n");
    fixture.cgroup(u"snap.book.reader.74e84b05-cf8b-46f6-938a-eae575c215a9.scope"_s, "105\n");
    fixture.cgroup(u"tools.slice/app-folder\\x2dtool.service"_s, "106\n");
    fixture.cgroup(u"app-hidden@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-gnome\\x2donly@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-excluded@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-autostart@autostart.service"_s, "200\n");
    fixture.cgroup(u"app-dbus-example@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-unknown@uuid.service"_s, "200\n");
    fixture.pss(101, 100);
    fixture.pss(102, 200);
    fixture.pss(103, 300);
    fixture.pss(104, 400);
    fixture.pss(105, 500);
    fixture.file(u"proc/106/stat"_s, "106 (tool) S 1\n");
    fixture.pss(200, 900);

    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    QCOMPARE(memory.total, 10000);
    QCOMPARE(memory.available, 5000);
    QCOMPARE(memory.apps.size(), 5);
    QCOMPARE(memory.apps[0].id, u"book_reader"_s);
    QCOMPARE(memory.apps[0].kib, 500);
    QCOMPARE(memory.apps[1].id, u"my-browser"_s);
    QCOMPARE(memory.apps[1].icon, u"test-app"_s);
    QCOMPARE(memory.apps[1].kib, 600);
    QVERIFY(!memory.apps[1].partial);
    QCOMPARE(memory.apps[2].name, u"Linux"_s);
    QCOMPARE(memory.apps[2].kib, 3950);
    QVERIFY(memory.apps[2].partial);
    QCOMPARE(memory.apps[3].id, u"org.example.Paint"_s);
    QCOMPARE(memory.apps[3].kib, 400);
    QCOMPARE(memory.apps[4].id, u"folder-tool"_s);
    QVERIFY(!memory.apps[4].kib);
    QVERIFY(memory.apps[4].partial);

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 9999 kB\n");
    QCOMPARE(readMemory(fixture.paths, u"Linux"_s).apps[2].kib, 0);
}

void SystemDataTest::processFallback()
{
    Fixture fixture;
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=env -u OLD_NAME TEST=1 \"/fixture/terminal window\" %U\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor %F\n");
    fixture.desktop(u"helper"_s, "Helper", "Exec=/fixture/helper\nNotShowIn=KDE;\n");
    fixture.proc(301, 1, u"/fixture/terminal window"_s, "terminal ) window");
    fixture.proc(302, 301, u"/fixture/editor"_s);
    fixture.proc(303, 302, u"/fixture/worker"_s);
    fixture.proc(304, 1, u"/fixture/editor (deleted)"_s);
    fixture.proc(305, 1, u"/fixture/helper"_s);
    fixture.pss(301, 100);
    fixture.pss(302, 200);
    fixture.pss(303, 300);
    fixture.pss(304, 400);
    fixture.pss(305, 500);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), 3);
    QCOMPARE(apps[0].id, u"editor"_s);
    QCOMPARE(apps[0].kib, 400);
    QCOMPARE(apps[2].id, u"terminal"_s);
    QCOMPARE(apps[2].kib, 600);
    QCOMPARE(apps[0].controlExecutables.value(u"304"_s), u"/fixture/editor"_s);
    QCOMPARE(apps[2].controlExecutables.keys(), QStringList{u"301"_s});
}

void SystemDataTest::systemdAppInventory()
{
    Fixture fixture;
    fixture.desktop(u"background"_s, "Background", "Exec=/fixture/background\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.proc(100, 1, u"/fixture/background"_s);
    fixture.proc(101, 1, u"/fixture/editor"_s);
    fixture.pss(100, 5000);
    fixture.pss(101, 1200);

    const auto manager = fixture.paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service"_s.arg(fixture.paths.uid));
    QVERIFY(QDir().mkpath(manager));
    const auto slice = QDir(manager).filePath(u"app.slice"_s);
    MemoryCollector collector(fixture.paths);
    const auto ids = [&] {
        QStringList result;
        for (const auto &app : collector.read(u"Linux"_s).apps) {
            result.append(app.id);
        }
        return result;
    };
    const QStringList systemOnly{QString()};
    const QStringList withEditor{u"editor"_s, QString()};
    QCOMPARE(ids(), systemOnly);
    QVERIFY(QDir().mkpath(slice));
    QCOMPARE(ids(), systemOnly);
    fixture.cgroup(u"app-editor-101.scope"_s, {});
    QCOMPARE(ids(), systemOnly);
    fixture.cgroup(u"app-unknown-101.scope"_s, "101\n");
    QCOMPARE(ids(), withEditor);
    fixture.cgroup(u"app-unknown-101.scope"_s, {});
    fixture.cgroup(u"app-editor-101.scope"_s, "101\n");
    QCOMPARE(ids(), withEditor);
    fixture.cgroup(u"app-editor-101.scope"_s, {});
    QCOMPARE(ids(), systemOnly);
}

void SystemDataTest::launcherPrefixes_data()
{
    QTest::addColumn<QString>("unit");
    QTest::addColumn<QStringList>("entries");
    QTest::addColumn<QString>("expected");
    QTest::newRow("scope") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s} << u"firefox"_s;
    QTest::newRow("service") << u"app-gnome-shell-firefox@id.service"_s
        << QStringList{u"firefox"_s} << u"firefox"_s;
    QTest::newRow("exact-id-first") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"shell-firefox"_s, u"gnome-shell-firefox"_s} << u"gnome-shell-firefox"_s;
    QTest::newRow("longest-suffix-first") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"shell-firefox"_s} << u"shell-firefox"_s;
    QTest::newRow("escaped-id") << u"app-gnome-shell-my\\x2dfirefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"my-firefox"_s} << u"my-firefox"_s;
    QTest::newRow("escaped-dash-is-not-a-prefix") << u"app-my\\x2dfirefox-1234.scope"_s
        << QStringList{u"firefox"_s} << QString();
}

void SystemDataTest::launcherPrefixes()
{
    QFETCH(QString, unit);
    QFETCH(QStringList, entries);
    QFETCH(QString, expected);
    Fixture fixture;
    for (const auto &id : entries) {
        fixture.desktop(id, id.toUtf8(), "Exec=/fixture/launcher-wrapper\n");
    }
    fixture.proc(101, 1, u"/fixture/browser"_s);
    fixture.pss(101, 1200);
    fixture.cgroup(unit, "101\n");

    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    QCOMPARE(apps.size(), expected.isEmpty() ? 1 : 2);
    if (!expected.isEmpty()) {
        const auto row = std::ranges::find(apps, expected, &AppMemory::id);
        QVERIFY(row != apps.end());
        QCOMPARE(row->kib, 1200);
    }
}

void SystemDataTest::splitApplication()
{
    Fixture fixture;
    fixture.desktop(u"c++"_s, "C++");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.cgroup(u"app-c\\x2b\\x2b@123.service"_s, "100\n");
    fixture.cgroup(u"app-editor@abc.service"_s, "101\n");
    fixture.cgroup(u"app-org.chromium.Chromium-200.scope"_s, "200\n201\n202\n");
    fixture.proc(101, 200, u"/fixture/editor"_s);
    fixture.proc(200, 1, u"/fixture/editor"_s);
    fixture.proc(201, 200, u"/fixture/helper"_s);
    fixture.proc(202, 1, u"/fixture/other"_s);
    fixture.pss(100, 300);
    fixture.pss(101, 200);
    fixture.pss(200, 400);
    fixture.pss(201, 100);
    fixture.pss(202, 700);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), 3);
    QCOMPARE(apps[0].id, u"c++"_s);
    QCOMPARE(apps[0].kib, 300);
    QCOMPARE(apps[1].id, u"editor"_s);
    QCOMPARE(apps[1].kib, 700);
}

void SystemDataTest::sharedExecutableAttribution()
{
    Fixture fixture;
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    fixture.cgroup(u"app-terminal-100.scope"_s, "100\n101\n");
    fixture.cgroup(u"arch-update-notification.service"_s, "200\n201\n");
    fixture.cgroup(u"app-unknown-300.scope"_s, "300\n301\n");
    fixture.proc(100, 1, u"/fixture/terminal"_s);
    fixture.proc(101, 100, u"/usr/bin/bash"_s);
    fixture.proc(200, 1, u"/usr/bin/bash"_s);
    fixture.proc(201, 200, u"/usr/bin/sleep"_s);
    fixture.proc(300, 1, u"/usr/bin/bash"_s);
    // A child split into another app scope still belongs to the terminal.
    fixture.proc(301, 101, u"/usr/bin/bash"_s);
    fixture.pss(100, 1000);
    fixture.pss(101, 100);
    fixture.pss(200, 3000);
    fixture.pss(201, 5000);
    fixture.pss(300, 2000);
    fixture.pss(301, 100);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), 2);
    QCOMPARE(apps[1].id, u"terminal"_s);
    QCOMPARE(apps[1].kib, 1200);
}

void SystemDataTest::excludesDbusSubtree_data()
{
    QTest::addColumn<bool>("matchedAppScope");
    QTest::newRow("systemd-matching") << true;
    QTest::newRow("systemd-unmatched-only") << false;
}

void SystemDataTest::excludesDbusSubtree()
{
    QFETCH(bool, matchedAppScope);
    Fixture fixture;
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.desktop(u"helper"_s, "Helper", "Exec=/fixture/helper\n");
    const auto dbus = u"nested.slice/app-dbus\\x2d:1.2\\x2dorg.example.Helper.slice/"_s;
    fixture.cgroup(dbus + u"dbus-:1.2-org.example.Helper@0.service"_s, "200\n");
    fixture.cgroup(dbus + u"nested.slice/app-helper-201.scope"_s, "201\n");
    fixture.cgroup(u"app-unknown-202.scope"_s, "202\n");
    if (matchedAppScope) {
        fixture.cgroup(u"app-editor-100.scope"_s, "100\n");
    }
    fixture.proc(100, 1, u"/fixture/editor"_s);
    fixture.proc(200, 1, u"/fixture/helper"_s);
    fixture.proc(201, 200, u"/fixture/helper"_s);
    fixture.proc(202, 200, u"/fixture/editor"_s);
    fixture.pss(100, 1200);
    fixture.pss(200, 3000);
    fixture.pss(201, 5000);
    fixture.pss(202, 2000);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), matchedAppScope ? 2 : 1);
    if (matchedAppScope) {
        QCOMPARE(apps[0].id, u"editor"_s);
        QCOMPARE(apps[0].kib, 1200);
    }
}

void SystemDataTest::zombieAndCache()
{
    Fixture fixture;
    fixture.desktop(u"app"_s, "Old");
    fixture.cgroup(u"app-app-123.scope"_s, "100\n101\n");
    fixture.pss(100, 100);
    fixture.file(u"proc/101/stat"_s, "101 (child) Z 100 0 0\n");
    fixture.file(u"proc/101/smaps_rollup"_s, {});
    MemoryCollector collector(fixture.paths);
    const auto first = collector.read(u"Linux"_s).apps;
    QCOMPARE(first.size(), 2);
    QVERIFY(!first[0].partial);
    QVERIFY(!first[1].partial);
    QCOMPARE(first[1].name, u"Old"_s);
    fixture.desktop(u"app"_s, "Renamed application");
    const auto second = collector.read(u"Linux"_s).apps;
    QCOMPARE(second[1].name, u"Renamed application"_s);
}

void SystemDataTest::directoryCacheAndParser()
{
    Fixture fixture;
    // Exercise CRLF, extra trailing tokens, overflow, and negative values.
    fixture.file(u"proc/meminfo"_s,
                 "MemTotal: 10000 kB\r\n"
                 "MemAvailable: 6000 kB\r\n"
                 "Bogus: 10 kB extra\n"
                 "Negative: -5 kB\n");
    fixture.cgroup(u"app-later-100.scope"_s, "100\n");
    fixture.pss(100, 400);
    MemoryCollector collector(fixture.paths);
    // First read: applications directory does not exist yet.
    const auto before = collector.read(u"Linux"_s);
    QCOMPARE(before.total, 10000);
    QCOMPARE(before.available, 6000);
    QCOMPARE(before.apps.size(), 1);

    // Create applications directory and add a desktop file: cache must notice immediately.
    fixture.desktop(u"later"_s, "Later App", "Exec=/fixture/later\n");
    const auto afterAdd = collector.read(u"Linux"_s);
    QCOMPARE(afterAdd.apps.size(), 2);
    QCOMPARE(afterAdd.apps[0].id, u"later"_s);
    QCOMPARE(afterAdd.apps[0].kib, 400);

    // Also add a desktop file in a subdirectory and a process matching via cached launcher index.
    fixture.desktop(u"sub/tool"_s, "Sub Tool", "Exec=/fixture/subtool\n");
    fixture.cgroup(u"app-unknown-200.scope"_s, "200\n");
    fixture.proc(200, 1, u"/fixture/subtool"_s);
    fixture.file(u"proc/200/smaps_rollup"_s, "Pss: 300 kB\r\nPss_File: 500 kB\r\n");
    const auto afterSub = collector.read(u"Linux"_s);
    QCOMPARE(afterSub.apps.size(), 3);
    QCOMPARE(afterSub.apps[2].id, u"sub-tool"_s);
    QCOMPARE(afterSub.apps[2].kib, 300);

    // Remove the desktop file: cache must drop it on the next read.
    QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/later.desktop"_s)));
    const auto afterRemove = collector.read(u"Linux"_s);
    QCOMPARE(afterRemove.apps.size(), 2);
    QCOMPARE(afterRemove.apps[1].id, u"sub-tool"_s);
}

void SystemDataTest::launcherMetadataChanges_data()
{
    QTest::addColumn<bool>("systemd");
    QTest::newRow("unmatched-scope") << true;
    QTest::newRow("process-fallback") << false;
}

void SystemDataTest::launcherMetadataChanges()
{
    QFETCH(bool, systemd);
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-old\n");
    if (systemd) {
        fixture.cgroup(u"app-unknown-100.scope"_s, "100\n");
    }
    fixture.proc(100, 1, u"/fixture/editor-old"_s);
    fixture.pss(100, 400);

    MemoryCollector collector(fixture.paths);
    const auto verifyVisible = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].id, u"editor"_s);
        QCOMPARE(apps[0].name, u"Editor"_s);
        QCOMPARE(apps[0].kib, 400);
        QCOMPARE(apps[1].kib, 4690);
    };
    verifyVisible();

    // Modify the desktop file in place, with no change to its directory.
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\n");
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/100/exe"_s)));
    fixture.proc(100, 1, u"/fixture/editor-replacement"_s);
    verifyVisible();

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\nHidden=true\n");
    const auto hidden = collector.read(u"System"_s).apps;
    QCOMPARE(hidden.size(), 1);
    QVERIFY(hidden[0].id.isEmpty());
    QCOMPARE(hidden[0].kib, 5000);

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\n");
    verifyVisible();
}

void SystemDataTest::desktopLinkTargets_data()
{
    QTest::addColumn<bool>("lowerPriorityEntry");
    QTest::newRow("only-link") << false;
    QTest::newRow("with-system-entry") << true;
}

void SystemDataTest::desktopLinkTargets()
{
    QFETCH(bool, lowerPriorityEntry);
    Fixture fixture;
    const auto link = fixture.dir.filePath(u"user-data/applications/link.desktop"_s);
    const auto target = fixture.dir.filePath(u"external/target.desktop"_s);
    QVERIFY(QDir().mkpath(QFileInfo(link).absolutePath()));
    QVERIFY(QFile::link(target, link));
    if (lowerPriorityEntry) {
        fixture.desktop(u"link"_s, "Lower priority");
    }
    fixture.cgroup(u"app-link-100.scope"_s, "100\n");
    fixture.pss(100, 400);

    MemoryCollector collector(fixture.paths);
    const auto verifyUnavailable = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        QCOMPARE(apps.size(), lowerPriorityEntry ? 2 : 1);
        if (lowerPriorityEntry) {
            QCOMPARE(apps[0].id, u"link"_s);
            QCOMPARE(apps[0].name, u"Lower priority"_s);
        }
    };
    verifyUnavailable();

    fixture.file(u"external/target.desktop"_s, "[Desktop Entry]\nType=Application\nName=Higher priority\n");
    const auto available = collector.read(u"System"_s).apps;
    QCOMPARE(available.size(), 2);
    QCOMPARE(available[0].id, u"link"_s);
    QCOMPARE(available[0].name, u"Higher priority"_s);
    QCOMPARE(available[0].kib, 400);

    QVERIFY(QFile::remove(target));
    verifyUnavailable();
}

void SystemDataTest::cancelVersion()
{
    Fixture fixture;
    fixture.file(u"plasmashell"_s, "#!/bin/sh\nexec sleep 10\n");
    fixture.paths.plasmaShell = fixture.dir.filePath(u"plasmashell"_s);
    QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    using namespace std::chrono_literals;
    for (const bool cancel : {false, true}) {
        QElapsedTimer elapsed;
        elapsed.start();
        std::stop_source stop;
        std::jthread cancelThread;
        if (cancel) {
            cancelThread = std::jthread([&] { std::this_thread::sleep_for(80ms); stop.request_stop(); });
        }
        QVERIFY(readMachineInfo(fixture.paths, stop.get_token()).plasmaVersion.isEmpty());
        QVERIFY(elapsed.elapsed() < (cancel ? 800 : 1000));
    }
}

void SystemDataTest::unavailableMemory()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10 GB\nMemAvailable: unknown kB\n");
    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    QVERIFY(!memory.total);
    QVERIFY(!memory.available);
    QVERIFY(!memory.swaps);
    QCOMPARE(memory.apps.size(), 1);
    QVERIFY(!memory.apps.front().kib);
}

void SystemDataTest::plasmaFallback()
{
    Fixture fixture;
    const auto path = u"plasmashell"_s;
    fixture.file(path, "#!/bin/sh\n[ \"$1\" = --version ] && printf 'plasmashell 6.8.3\\n'\n");
    fixture.paths.plasmaShell = fixture.dir.filePath(path);
    QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QCOMPARE(readMachineInfo(fixture.paths).plasmaVersion, u"6.8.3"_s);
}

void SystemDataTest::cpuModel()
{
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n\n"
               "processor\t: 1\nmodel name\t: Should Not Be Read\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuModel, u"Intel Core Ultra 7 270K Plus"_s);
        QCOMPARE(info.cpuRawModel, u"Intel(R) Core(TM) Ultra 7 270K Plus"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: AMD Ryzen 9 5950X 16-Core Processor\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"AMD Ryzen 9 5950X"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"Intel Core i7-8700"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: AMD Ryzen 7 5700G with Radeon Graphics\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"AMD Ryzen 7 5700G"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: AMD Ryzen 5 4600H w/ Radeon Vega Graphics\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"AMD Ryzen 5 4600H"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t:   Intel(R)   Core(tm)  i5-12400   Processor  \n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"Intel Core i5-12400"_s);
    }
    {
        // Arm without model name: never fall back to devicetree board model or generic Processor/Hardware (#11).
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               "Processor\t: AArch64 Processor rev 4 (aarch64)\n"
               "CPU implementer\t: 0x41\n"
               "Hardware\t: BCM2712\n");
        f.file(u"sys/firmware/devicetree/base/model"_s, "Raspberry Pi 5 Model B Rev 1.0\0");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuModel, u"Unknown processor"_s);
        QVERIFY(info.cpuRawModel.isEmpty());
    }
    {
        // Missing cpuinfo.
        Fixture f;
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuModel, u"Unknown processor"_s);
        QVERIFY(info.cpuRawModel.isEmpty());
    }
    {
        // Pre-cancelled stop token stops reading early.
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        std::stop_source stop;
        stop.request_stop();
        const auto info = readMachineInfo(f.paths, stop.get_token());
        QVERIFY(info.cpuRawModel.isEmpty());
        QVERIFY(!info.cpuThreads);
        QVERIFY(info.gpus.isEmpty());
    }
}

void SystemDataTest::cpuTopology()
{
    const auto writeFlatCores = [](Fixture &f, int count, const QString &file = u"core_cpus_list"_s) {
        f.file(u"sys/devices/system/cpu/online"_s, QByteArray("0-") + QByteArray::number(count - 1) + "\n");
        f.file(u"sys/devices/system/cpu/present"_s, QByteArray("0-") + QByteArray::number(count - 1) + "\n");
        for (int i = 0; i < count; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/%2"_s.arg(i).arg(file),
                   QByteArray::number(i) + "\n");
        }
    };

    // 1. This machine: 8 P + 16 E, 24 threads, capacities 1024/1012/768.
    {
        Fixture f;
        writeFlatCores(f, 24);
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-7\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "8-23\n");
        for (int i = 0; i < 24; ++i) {
            const QByteArray cap = (i == 1 || i == 4) ? "1024\n" : (i < 8 ? "1012\n" : "768\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpu_capacity"_s.arg(i), cap);
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(24));
        QCOMPARE(info.cpuThreads, std::optional<int>(24));
        QCOMPARE(info.performanceCores, std::optional<int>(8));
        QCOMPARE(info.efficiencyCores, std::optional<int>(16));
        QCOMPARE(info.offlineCpus, std::optional<int>(0));
    }

    // 2. Alder Lake style: 8 P (2 threads each: 0-15) + 8 E (16-23) = 16 cores, 24 threads.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-23\n");
        f.file(u"sys/devices/system/cpu/present"_s, "0-23\n");
        for (int p = 0; p < 8; ++p) {
            const auto pair = QByteArray::number(2 * p) + "," + QByteArray::number(2 * p + 1) + "\n";
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(2 * p), pair);
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(2 * p + 1), pair);
        }
        for (int e = 16; e < 24; ++e) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(e), QByteArray::number(e) + "\n");
        }
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-15\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "16-23\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(16));
        QCOMPARE(info.cpuThreads, std::optional<int>(24));
        QCOMPARE(info.performanceCores, std::optional<int>(8));
        QCOMPARE(info.efficiencyCores, std::optional<int>(8));
    }

    // 3. Plain SMT (8 cores, 16 threads) using legacy thread_siblings_list fallback.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-15\n");
        for (int c = 0; c < 8; ++c) {
            const auto pair = QByteArray::number(c) + "," + QByteArray::number(c + 8) + "\n";
            f.file(u"sys/devices/system/cpu/cpu%1/topology/thread_siblings_list"_s.arg(c), pair);
            f.file(u"sys/devices/system/cpu/cpu%1/topology/thread_siblings_list"_s.arg(c + 8), pair);
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(8));
        QCOMPARE(info.cpuThreads, std::optional<int>(16));
        QVERIFY(!info.performanceCores);
        QVERIFY(!info.efficiencyCores);
    }

    // 4. No SMT (8 cores, 8 threads) with favored capacities (1024/1012) and no PMU masks -> no P/E split (#7).
    {
        Fixture f;
        writeFlatCores(f, 8);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpu_capacity"_s.arg(i), i < 2 ? "1024\n" : "1012\n");
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(8));
        QCOMPARE(info.cpuThreads, std::optional<int>(8));
        QVERIFY(!info.performanceCores);
        QVERIFY(!info.efficiencyCores);
    }

    // 5. Invalid PMU masks: overlap, missing CPU, and splitting SMT siblings -> no P/E split.
    for (int mode = 0; mode < 3; ++mode) {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        f.file(u"sys/devices/system/cpu/cpu0/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu1/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu2/topology/core_cpus_list"_s, "2\n");
        f.file(u"sys/devices/system/cpu/cpu3/topology/core_cpus_list"_s, "3\n");
        if (mode == 0) { // overlap
            f.file(u"sys/devices/cpu_core/cpus"_s, "0-2\n");
            f.file(u"sys/devices/cpu_atom/cpus"_s, "2-3\n");
        } else if (mode == 1) { // miss CPU 3
            f.file(u"sys/devices/cpu_core/cpus"_s, "0-1\n");
            f.file(u"sys/devices/cpu_atom/cpus"_s, "2\n");
        } else { // split SMT siblings 0 and 1
            f.file(u"sys/devices/cpu_core/cpus"_s, "0,2\n");
            f.file(u"sys/devices/cpu_atom/cpus"_s, "1,3\n");
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(3));
        QCOMPARE(info.cpuThreads, std::optional<int>(4));
        QVERIFY(!info.performanceCores);
        QVERIFY(!info.efficiencyCores);
    }

    // 6. Offline CPUs = present - online (not possible); PMU masks intersected with online.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/possible"_s, "0-63\n");
        f.file(u"sys/devices/system/cpu/present"_s, "0-7\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-5\n");
        for (int i = 0; i < 6; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
        }
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-3\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "4-7\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(6));
        QCOMPARE(info.cpuThreads, std::optional<int>(6));
        QCOMPARE(info.performanceCores, std::optional<int>(4));
        QCOMPARE(info.efficiencyCores, std::optional<int>(2));
        QCOMPARE(info.offlineCpus, std::optional<int>(2));
    }

    // 7. Missing topology files -> core count unknown.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuThreads, std::optional<int>(4));
        QVERIFY(!info.cpuCores);
    }
}

void SystemDataTest::cpuTopologyDetails()
{
    Fixture f;
    f.file(u"proc/cpuinfo"_s, "vendor_id : GenuineIntel\n");
    f.file(u"sys/devices/system/cpu/present"_s, "0-31\n");
    f.file(u"sys/devices/system/cpu/online"_s, "0-30\n");
    f.file(u"sys/devices/cpu_core/cpus"_s, "0-7,16-23\n");
    f.file(u"sys/devices/cpu_atom/cpus"_s, "8-15,24-31\n");
    for (int cpu = 0; cpu < 32; ++cpu) {
        const auto base = u"sys/devices/system/cpu/cpu%1/"_s.arg(cpu);
        const int low = cpu % 16;
        const bool p = low < 8;
        const bool favored = p && (low == 1 || low == 4);
        const QByteArray members = p ? QByteArray::number(low + 16) + ',' + QByteArray::number(low)
                                     : QByteArray::number(cpu);
        f.file(base + u"topology/core_cpus_list"_s, members + '\n');
        f.file(base + u"topology/physical_package_id"_s, "0\n");
        f.file(base + u"topology/core_id"_s, QByteArray::number(p ? low : cpu) + '\n');
        if (p) {
            f.file(base + u"acpi_cppc/highest_perf"_s, favored ? "88\n" : "87\n");
        }
        if (cpu != 31) {
            f.file(base + u"cpufreq/cpuinfo_max_freq"_s, favored ? "5500000\n" : p ? "5400000\n" : "4700000\n");
            f.file(base + u"cpufreq/base_frequency"_s, p ? "3700000\n" : "3200000\n");
        }
    }
    const auto info = readMachineInfo(f.paths);
    QCOMPARE(info.cpuThreads, 31);
    QCOMPARE(info.performanceCores, 8);
    QCOMPARE(info.efficiencyCores, 15);
    QCOMPARE(info.cpuTopology.size(), 32);
    const auto &low = info.cpuTopology[1];
    const auto &high = info.cpuTopology[17];
    QCOMPARE(low.kind, CpuKind::Performance);
    QCOMPARE(low.packageId, 0);
    QCOMPARE(low.coreId, 1);
    QCOMPARE(low.siblingIndex, 1);
    QCOMPARE(high.siblingIndex, 0);
    QCOMPARE(low.siblingLeader, 17);
    QCOMPARE(high.siblingLeader, 17);
    QVERIFY(low.favored && high.favored);
    QCOMPARE(low.maxKHz, 5500000u);
    QCOMPARE(low.baseKHz, 3700000u);
    const auto &offline = info.cpuTopology[31];
    QCOMPARE(offline.cpu, 31);
    QCOMPARE(offline.online, false);
    QCOMPARE(offline.kind, CpuKind::Efficiency);
    QVERIFY(!offline.maxKHz && !offline.baseKHz);
    QCOMPARE(info.favoredPClocks.maxKHz, 5500000u);
    QCOMPARE(info.otherPClocks.maxKHz, 5400000u);
    QCOMPARE(info.eClocks.maxKHz, 4700000u);
    QCOMPARE(info.eClocks.baseKHz, 3200000u);

    Fixture plain;
    plain.file(u"sys/devices/system/cpu/present"_s, "0-1\n");
    plain.file(u"sys/devices/system/cpu/online"_s, "1\n");
    plain.file(u"sys/devices/system/cpu/cpu1/cpufreq/cpuinfo_max_freq"_s, "4600000\n");
    const auto missing = readMachineInfo(plain.paths);
    QCOMPARE(missing.cpuTopology.size(), 2);
    QCOMPARE(missing.cpuTopology[0].online, false);
    QCOMPARE(missing.cpuTopology[1].online, true);
    QCOMPARE(missing.cpuTopology[1].kind, CpuKind::Plain);
    QVERIFY(!missing.cpuTopology[1].coreId && !missing.cpuTopology[1].siblingIndex);
    QCOMPARE(missing.plainClocks.maxKHz, 4600000u);
}

void SystemDataTest::favoredCores()
{
    const auto makeIntelHybrid = [](Fixture &f) {
        f.file(u"proc/cpuinfo"_s,
               "processor\t: 0\nvendor_id\t: GenuineIntel\n"
               "model name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n"
               "flags\t\t: fpu sse hwp hwp_epp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-23\n");
        f.file(u"sys/devices/system/cpu/present"_s, "0-23\n");
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
        }
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-7\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "8-23\n");
    };

    // 1. This machine: CPPC highest_perf 88 on CPUs 1 & 4, 87 on other P-cores, 66 on E-cores.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            const QByteArray perf = (i == 1 || i == 4) ? "88\n" : (i < 8 ? "87\n" : "66\n");
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), perf);
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->count, 2);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{1, 4}));
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::Cppc);
        QCOMPARE(info.favoredCores->highestValue, quint64(88));
        QCOMPARE(info.favoredCores->otherMaxValue, quint64(87));
        QVERIFY(info.favoredCores->fromPerformanceCores);
    }

    // 2. Fallback to cpuinfo_max_freq under intel_pstate + HWP when CPPC is absent.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            const QByteArray freq = (i == 1 || i == 4) ? "5500000\n" : (i < 8 ? "5400000\n" : "4700000\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), freq);
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->count, 2);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{1, 4}));
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::MaxFreq);
        QCOMPARE(info.favoredCores->highestValue, quint64(5500000));
        QCOMPARE(info.favoredCores->otherMaxValue, quint64(5400000));
    }

    // 3. Hybrid with all P-cores equal (87) and lower E-cores (66) -> none, not 8!
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), i < 8 ? "87\n" : "66\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 4. Intel hybrid with PMU masks removed (and no /sys/devices/cpu) -> none!
    {
        Fixture f;
        makeIntelHybrid(f);
        QVERIFY(QFile::remove(f.dir.filePath(u"sys/devices/cpu_core/cpus"_s)));
        QVERIFY(QFile::remove(f.dir.filePath(u"sys/devices/cpu_atom/cpus"_s)));
        QVERIFY(QDir(f.dir.filePath(u"sys/devices/cpu_core"_s)).removeRecursively());
        QVERIFY(QDir(f.dir.filePath(u"sys/devices/cpu_atom"_s)).removeRecursively());
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), i < 8 ? "87\n" : "66\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 5. AMD Zen 5 + Zen 5c and dual-CCD X3D -> none (#14).
    for (const bool x3d : {false, true}) {
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               x3d ? "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 9 9950X3D 16-Core Processor\n"
                   : "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen AI 9 HX 370 w/ Radeon 890M\n");
        const int n = x3d ? 16 : 12;
        f.file(u"sys/devices/system/cpu/online"_s, QByteArray("0-") + QByteArray::number(n - 1) + "\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        for (int i = 0; i < n; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
            const bool fast = x3d ? (i < 8) : (i < 4);
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), fast ? "196\n" : "130\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "amd-pstate-epp\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), fast ? "5750000\n" : "3300000\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 6. Non-hybrid Intel (/sys/devices/cpu exists, no cpu_core/cpu_atom) with SMT favored cores -> counted as cores!
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Intel(R) Core(TM) i9-10900K CPU @ 3.70GHz\n"
               "flags\t\t: fpu hwp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-7\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        for (int c = 0; c < 4; ++c) {
            const auto pair = QByteArray::number(2 * c) + "," + QByteArray::number(2 * c + 1) + "\n";
            const QByteArray perf = (c < 2) ? "53\n" : "51\n";
            for (int t : {2 * c, 2 * c + 1}) {
                f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(t), pair);
                f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(t), perf);
            }
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->count, 2);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{0, 1, 2, 3}));
        QVERIFY(!info.favoredCores->fromPerformanceCores);
    }

    // 7. Missing CPPC on one core -> none (and must not fall back to cpuinfo_max_freq!).
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), i == 1 ? "5500000\n" : "5400000\n");
            if (i != 3) {
                f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), i == 1 ? "88\n" : "87\n");
            }
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 8. SMT siblings disagreeing -> none.
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nvendor_id\t: GenuineIntel\nflags\t\t: hwp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        f.file(u"sys/devices/system/cpu/cpu0/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu1/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu2/topology/core_cpus_list"_s, "2,3\n");
        f.file(u"sys/devices/system/cpu/cpu3/topology/core_cpus_list"_s, "2,3\n");
        f.file(u"sys/devices/system/cpu/cpu0/acpi_cppc/highest_perf"_s, "88\n");
        f.file(u"sys/devices/system/cpu/cpu1/acpi_cppc/highest_perf"_s, "87\n");
        f.file(u"sys/devices/system/cpu/cpu2/acpi_cppc/highest_perf"_s, "87\n");
        f.file(u"sys/devices/system/cpu/cpu3/acpi_cppc/highest_perf"_s, "87\n");
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 9. acpi-cpufreq without CPPC -> none.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "acpi-cpufreq\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), i == 1 ? "5500000\n" : "5400000\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 10. Flat turbo-disabled cpuinfo_max_freq -> none.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), "3600000\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 11. CPPC 255 (0xff, "not provided") on a favored core (#16): never ranked
    //     as a number; intel_pstate uses HWP, so cpuinfo_max_freq ranks all cores.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i),
                   i == 4 ? "255\n" : (i == 1 ? "88\n" : (i < 8 ? "87\n" : "66\n")));
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            const QByteArray freq = (i == 1 || i == 4) ? "5500000\n" : (i < 8 ? "5400000\n" : "4700000\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), freq);
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::MaxFreq);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{1, 4}));
    }
    // ... and with 255 but no usable fallback: none, never "the 255 core".
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i),
                   i == 2 ? "255\n" : (i < 8 ? "87\n" : "66\n"));
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 12. CPPC only on each core's second thread (#16): incomplete CPPC, so no
    //     count, and no silent switch to cpuinfo_max_freq. A sentinel does not
    //     override missing, invalid or conflicting readings elsewhere (#22).
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nvendor_id\t: GenuineIntel\nflags\t\t: hwp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        for (int t = 0; t < 4; ++t) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(t), t < 2 ? "0,1\n" : "2,3\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(t), "intel_pstate\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(t), t < 2 ? "5300000\n" : "5100000\n");
        }
        f.file(u"sys/devices/system/cpu/cpu1/acpi_cppc/highest_perf"_s, "53\n");
        f.file(u"sys/devices/system/cpu/cpu3/acpi_cppc/highest_perf"_s, "51\n");
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());

        f.file(u"sys/devices/system/cpu/cpu1/acpi_cppc/highest_perf"_s, "255\n");
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
        f.file(u"sys/devices/system/cpu/cpu0/acpi_cppc/highest_perf"_s, "53\n");
        const auto secondCoreSibling = u"sys/devices/system/cpu/cpu2/acpi_cppc/highest_perf"_s;
        for (const char *reading : {"bad\n", "0\n", "52\n"}) {
            f.file(secondCoreSibling, reading);
            QVERIFY2(!readMachineInfo(f.paths).favoredCores.has_value(), reading);
        }
        f.file(secondCoreSibling, "51\n");
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::MaxFreq);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{0, 1}));
    }
}

void SystemDataTest::gpusAndNames()
{
    const auto addPciCard = [](Fixture &f, const QString &card, const QString &bdf, const QString &driver,
                               const QByteArray &vendor, const QByteArray &device, const QByteArray &rev,
                               const QByteArray &pciClass = "0x030000\n", const QByteArray &bootVga = "0\n") {
        const auto devRel = u"sys/devices/pci/%1"_s.arg(bdf);
        f.file(devRel + u"/vendor"_s, vendor);
        f.file(devRel + u"/device"_s, device);
        if (!rev.isEmpty()) { // Empty: no revision file (#18).
            f.file(devRel + u"/revision"_s, rev);
        }
        f.file(devRel + u"/class"_s, pciClass);
        f.file(devRel + u"/boot_vga"_s, bootVga);
        if (!driver.isEmpty()) {
            const auto drvDir = f.dir.filePath(u"sys/bus/pci/drivers/"_s + driver);
            QVERIFY(QDir().mkpath(drvDir));
            QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
        }
        const auto cardDir = f.dir.filePath(u"sys/class/drm/"_s + card);
        QVERIFY(QDir().mkpath(cardDir));
        QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
    };
    const auto addPlatformCard = [](Fixture &f, const QString &card, const QString &devName, const QString &driver) {
        const auto devRel = u"sys/devices/platform/"_s + devName;
        QVERIFY(QDir().mkpath(f.dir.filePath(devRel)));
        if (!driver.isEmpty()) {
            const auto drvDir = f.dir.filePath(u"sys/bus/platform/drivers/"_s + driver);
            QVERIFY(QDir().mkpath(drvDir));
            QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
        }
        const auto cardDir = f.dir.filePath(u"sys/class/drm/"_s + card);
        QVERIFY(QDir().mkpath(cardDir));
        QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
    };

    // 1. This machine's two cards + connectors/renderD/vgem/vkms/simpledrm to skip.
    {
        Fixture f;
        addPciCard(f, u"card1"_s, u"0000:00:02.0"_s, u"i915"_s, "0x8086\n", "0x7d67\n", "0x06\n", "0x030000\n", "0\n");
        addPciCard(f, u"card2"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0X1002\n", "0x7550\n", "0xc0\n", "0x030000\n", "1\n");
        addPlatformCard(f, u"card3"_s, u"vgem"_s, u"vgem"_s);
        addPlatformCard(f, u"card4"_s, u"vkms"_s, u"vkms"_s);
        // Real bindings (#17): simpledrm -> simple-framebuffer, efidrm -> efi-framebuffer.
        addPlatformCard(f, u"card5"_s, u"simple-framebuffer.0"_s, u"simple-framebuffer"_s);
        addPlatformCard(f, u"card7"_s, u"efi-framebuffer.0"_s, u"efi-framebuffer"_s);
        addPciCard(f, u"card6"_s, u"0000:00:10.0"_s, u"other"_s, "0x8086\n", "0x1234\n", "0x00\n", "0x060000\n", "0\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/class/drm/card1-DP-1"_s)));
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/class/drm/renderD128"_s)));
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, "# comment\n1.0.0\n7550,\tC0,\tAMD Radeon RX 9070 XT\n");
        f.file(u"run/udev/data/+pci:0000:00:02.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=Intel Corporation\n"
               "E:ID_MODEL_FROM_DATABASE=Arrow Lake-S [Intel Graphics]\n");
        f.file(u"run/udev/data/+pci:0000:04:00.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=Advanced Micro Devices, Inc. [AMD/ATI]\n"
               "E:ID_MODEL_FROM_DATABASE=Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]\n");

        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 2);
        QCOMPARE(gpus[0].name, u"AMD Radeon RX 9070 XT"_s);
        QCOMPARE(gpus[0].pciAddress, u"0000:04:00.0"_s);
        QVERIFY(gpus[0].bootVga);
        QCOMPARE(gpus[1].name, u"Intel Graphics (Arrow Lake-S)"_s);
        QCOMPARE(gpus[1].rawName, u"Arrow Lake-S [Intel Graphics]"_s);
        QCOMPARE(gpus[1].pciAddress, u"0000:00:02.0"_s);
        QVERIFY(!gpus[1].bootVga);
    }

    // 2. vgem/vkms alone -> excluded (0 GPUs); simpledrm alone -> listed!
    {
        Fixture f;
        addPlatformCard(f, u"card0"_s, u"vgem"_s, u"vgem"_s);
        addPlatformCard(f, u"card1"_s, u"vkms"_s, u"vkms"_s);
        QVERIFY(readMachineInfo(f.paths).gpus.isEmpty());
    }
    {
        Fixture f;
        addPlatformCard(f, u"card0"_s, u"simple-framebuffer.0"_s, u"simple-framebuffer"_s);
        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 1);
        QCOMPARE(gpus[0].name, u"simple-framebuffer"_s);
        QVERIFY(!gpus[0].hasPciIds);
    }

    // 3. No GPUs at all.
    {
        Fixture f;
        QVERIFY(readMachineInfo(f.paths).gpus.isEmpty());
    }

    // 3b. Missing revision (#18): never treated as 00, so a revision-00 amdgpu.ids
    //     entry for the same device must not match; udev names it instead.
    {
        Fixture f;
        addPciCard(f, u"card0"_s, u"0000:05:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x9830\n", {});
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, "9830,\t00,\tAMD Radeon HD 8400 / R3 Series\n");
        f.file(u"run/udev/data/+pci:0000:05:00.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=Advanced Micro Devices, Inc. [AMD/ATI]\n"
               "E:ID_MODEL_FROM_DATABASE=Kabini [Radeon HD 8400 / R3 Series]\n");
        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 1);
        QVERIFY(!gpus[0].revision.has_value());
        QCOMPARE(gpus[0].rawName, u"Kabini [Radeon HD 8400 / R3 Series]"_s);
        // "/" in the bracket reads as several models, so it stays as is (plan rule).
        QCOMPARE(gpus[0].name, u"AMD Kabini [Radeon HD 8400 / R3 Series]"_s);
    }

    // 4. amdgpu.ids miss (multi-model bracket), NVIDIA udev, pci.ids single-pass fallback, last resort, non-PCI ordering.
    {
        Fixture f;
        // Two boot_vga=1 cards tie-broken by PCI order; non-PCI cards last in numeric card order.
        addPciCard(f, u"card0"_s, u"0000:05:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc3\n", "0x030000\n", "1\n");
        addPciCard(f, u"card1"_s, u"0000:01:00.0"_s, u"nvidia"_s, "0x10de\n", "0x2204\n", "0xa1\n", "0x030000\n", "1\n");
        addPciCard(f, u"card2"_s, u"0000:03:00.0"_s, u"nouveau"_s, "0x1234\n", "0x5678\n", "0x01\n", "0x030200\n", "0\n");
        addPciCard(f, u"card3"_s, u"0000:06:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x9999\n", "0x00\n", "0x030000\n", "0\n");
        addPlatformCard(f, u"card10"_s, u"gpu-b"_s, u"msm"_s);
        addPlatformCard(f, u"card4"_s, u"gpu-a"_s, u"panfrost"_s);
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n"); // C3 misses
        f.file(u"run/udev/data/+pci:0000:01:00.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=NVIDIA Corporation\n"
               "E:ID_MODEL_FROM_DATABASE=GA102 [GeForce RTX 3090]\n");
        f.file(u"usr/share/hwdata/pci.ids"_s,
               "# pci.ids test\n"
               "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n"
               "\t7550  Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]\n"
               "\t\t1043 057f  Subsystem Ignored\n"
               "1234  Acme Graphics Corporation, Inc. [Test]\n"
               "\t5678  WonderChip [Turbo 3D]\n"
               "C 00  Unclassified device\n");

        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 6);
        // Boot GPUs first, in PCI order: 01:00.0 then 05:00.0.
        QCOMPARE(gpus[0].pciAddress, u"0000:01:00.0"_s);
        QCOMPARE(gpus[0].name, u"NVIDIA GeForce RTX 3090 (GA102)"_s);
        QCOMPARE(gpus[1].pciAddress, u"0000:05:00.0"_s);
        QCOMPARE(gpus[1].name, u"AMD Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]"_s);
        // Non-boot PCI GPUs in PCI order: 03:00.0 then 06:00.0.
        QCOMPARE(gpus[2].pciAddress, u"0000:03:00.0"_s);
        QCOMPARE(gpus[2].name, u"Acme Graphics Turbo 3D (WonderChip)"_s);
        QCOMPARE(gpus[3].pciAddress, u"0000:06:00.0"_s);
        QCOMPARE(gpus[3].name, u"Graphics device 1002:9999 (amdgpu)"_s);
        // Non-PCI cards last, in numeric card order: card4 before card10.
        QCOMPARE(gpus[4].drmCard, u"card4"_s);
        QCOMPARE(gpus[4].name, u"panfrost"_s);
        QCOMPARE(gpus[5].drmCard, u"card10"_s);
        QCOMPARE(gpus[5].name, u"msm"_s);
    }

    // 5. Malformed and oversized amdgpu.ids / pci.ids are capped and don't crash.
    {
        Fixture f;
        addPciCard(f, u"card0"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc0\n");
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, QByteArray("garbage line\n").repeated(50000));
        f.file(u"usr/share/pci.ids"_s, QByteArray("bad\n").repeated(20000));
        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 1);
        QCOMPARE(gpus[0].name, u"Graphics device 1002:7550 (amdgpu)"_s);
    }
}

void SystemDataTest::gpuNoWakeSentinels()
{
    // Every forbidden driver/power path is a READABLE sentinel watched with inotify IN_OPEN (#10, #15).
    Fixture f;
    const auto devRel = u"sys/devices/pci/0000:04:00.0"_s;
    f.file(devRel + u"/vendor"_s, "0x1002\n");
    f.file(devRel + u"/device"_s, "0x7550\n");
    f.file(devRel + u"/revision"_s, "0xc0\n");
    f.file(devRel + u"/class"_s, "0x030000\n");
    f.file(devRel + u"/boot_vga"_s, "1\n");
    const auto drvDir = f.dir.filePath(u"sys/bus/pci/drivers/amdgpu"_s);
    QVERIFY(QDir().mkpath(drvDir));
    QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
    const auto cardDir = f.dir.filePath(u"sys/class/drm/card2"_s);
    QVERIFY(QDir().mkpath(cardDir));
    QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
    f.file(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");
    // An NVIDIA card on the proprietary driver, so the NVIDIA proc sentinel sits
    // at a matching BDF and a vendor/driver-gated read would be caught (#21).
    const auto nvRel = u"sys/devices/pci/0000:01:00.0"_s;
    f.file(nvRel + u"/vendor"_s, "0x10de\n");
    f.file(nvRel + u"/device"_s, "0x2204\n");
    f.file(nvRel + u"/revision"_s, "0xa1\n");
    f.file(nvRel + u"/class"_s, "0x030000\n");
    f.file(nvRel + u"/boot_vga"_s, "0\n");
    const auto nvDrv = f.dir.filePath(u"sys/bus/pci/drivers/nvidia"_s);
    QVERIFY(QDir().mkpath(nvDrv));
    QVERIFY(QFile::link(nvDrv, f.dir.filePath(nvRel + u"/driver"_s)));
    const auto nvCard = f.dir.filePath(u"sys/class/drm/card1"_s);
    QVERIFY(QDir().mkpath(nvCard));
    QVERIFY(QFile::link(f.dir.filePath(nvRel), nvCard + u"/device"_s));
    f.file(u"run/udev/data/+pci:0000:01:00.0"_s,
           "E:ID_VENDOR_FROM_DATABASE=NVIDIA Corporation\nE:ID_MODEL_FROM_DATABASE=GA102 [GeForce RTX 3090]\n");

    const QStringList sentinels = {
        nvRel + u"/power/runtime_status"_s,
        devRel + u"/mem_info_vram_total"_s,
        devRel + u"/subsystem_vendor"_s,
        devRel + u"/subsystem_device"_s,
        devRel + u"/power/runtime_status"_s,
        devRel + u"/power/control"_s,
        u"proc/driver/nvidia/gpus/0000:01:00.0/information"_s,
        u"proc/driver/nvidia/gpus/0000:04:00.0/information"_s,
    };
    for (const auto &rel : sentinels) {
        f.file(rel, "sentinel\n");
    }

    const int inotifyFd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(inotifyFd >= 0);
    const auto closeFd = qScopeGuard([inotifyFd] { ::close(inotifyFd); });
    QHash<int, QString> watches;
    for (const auto &rel : sentinels) {
        const QByteArray path = QFile::encodeName(f.dir.filePath(rel));
        const int wd = ::inotify_add_watch(inotifyFd, path.constData(), IN_OPEN);
        QVERIFY2(wd >= 0, path.constData());
        watches.insert(wd, rel);
    }

    const auto drainOpened = [&] {
        QStringList opened;
        alignas(inotify_event) char buf[4096];
        for (;;) {
            const ssize_t n = ::read(inotifyFd, buf, sizeof(buf));
            if (n <= 0) {
                break;
            }
            for (ssize_t off = 0; off < n;) {
                const auto *ev = reinterpret_cast<const inotify_event *>(buf + off);
                if (ev->mask & IN_OPEN) {
                    opened.append(watches.value(ev->wd));
                }
                off += ssize_t(sizeof(inotify_event) + ev->len);
            }
        }
        return opened;
    };

    const auto info = readMachineInfo(f.paths);
    QCOMPARE(info.gpus.size(), 2);
    QCOMPARE(info.gpus[0].name, u"AMD Radeon RX 9070 XT"_s);
    QCOMPARE(info.gpus[1].name, u"NVIDIA GeForce RTX 3090 (GA102)"_s);
    QCOMPARE(drainOpened(), QStringList());

    // Negative control: deliberately opening a sentinel MUST trigger IN_OPEN.
    QFile probe(f.dir.filePath(sentinels.front()));
    QVERIFY(probe.open(QIODevice::ReadOnly));
    probe.close();
    const auto triggered = drainOpened();
    QVERIFY(triggered.contains(sentinels.front()));
}

void SystemDataTest::appCpuDeltaAndSystem_data()
{
    QTest::addColumn<bool>("shared");
    QTest::newRow("own-aggregate") << false;
    QTest::newRow("shared-aggregate") << true;
}

void SystemDataTest::appCpuDeltaAndSystem()
{
    QFETCH(bool, shared);
    using Mode = MemoryCollector::PssMode;
    Fixture fixture;
    const auto setProcStat = [&](quint64 user, quint64 nice, quint64 sys, quint64 idle,
                                 quint64 iowait, quint64 irq, quint64 softirq, quint64 steal,
                                 quint64 guest = 0, quint64 guestNice = 0) {
        fixture.file(u"proc/stat"_s,
                     QByteArray("cpu  ")
                         + QByteArray::number(user) + ' ' + QByteArray::number(nice) + ' '
                         + QByteArray::number(sys) + ' ' + QByteArray::number(idle) + ' '
                         + QByteArray::number(iowait) + ' ' + QByteArray::number(irq) + ' '
                         + QByteArray::number(softirq) + ' ' + QByteArray::number(steal) + ' '
                         + QByteArray::number(guest) + ' ' + QByteArray::number(guestNice) + "\n"
                         + "cpu0 100 0 100 1000 0 0 0 0 0 0\n");
    };
    const auto setPidStat = [&](int pid, const QByteArray &comm, quint64 utime, quint64 stime, quint64 startTime) {
        // Fields: 1=pid 2=(comm) 3=state 4..13=(10 zeros) 14=utime 15=stime 16..21=(6 zeros) 22=starttime
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (" + comm + ") S"
                         + QByteArray(" 0").repeated(10) + ' '
                         + QByteArray::number(utime) + ' ' + QByteArray::number(stime)
                         + QByteArray(" 0").repeated(6) + ' '
                         + QByteArray::number(startTime) + " 0\n");
    };

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"browser"_s, "Browser");
    fixture.desktop(u"idle"_s, "Idle App");
    fixture.cgroup(u"app-browser-1.scope"_s, "10\n11\n");
    fixture.cgroup(u"app-idle-2.scope"_s, "20\n");
    fixture.pss(10, 400);
    fixture.pss(11, 200);
    fixture.pss(20, 100);

    // Sample 1: baseline only — CPU % must never come from a single sample.
    setProcStat(1000, 100, 500, 8000, 200, 50, 50, 100, /*guest=*/500, /*guestNice=*/50);
    setPidStat(10, "Web ) Content", 300, 50, 1001);
    setPidStat(11, "browser", 100, 20, 1002);
    setPidStat(20, "idle", 500, 100, 1003);

    MemoryCollector collector(fixture.paths);
    CpuCollector cpu(fixture.paths, MachineInfo{});
    MemoryCollector::ReadSystemCpu source;
    if (shared)
        source = [&cpu](std::stop_token stop) { return cpu.captureStat(stop); };
    const auto first = collector.read(u"System"_s, {}, Mode::Refresh, source);
    QCOMPARE(first.apps.size(), 3);
    for (const auto &app : first.apps) {
        QVERIFY(!app.cpuPercent.has_value());
    }

    // Sample 2 (Scheduled, hits cached PSS fast path):
    // deltaTotal = 1000 (user+200, nice+0, sys+100, idle+600, iowait+50, irq+20, softirq+20, steal+10).
    // guest (+100) and guest_nice (+10) are already included in user/nice and must NOT inflate total.
    // deltaBusy = 200 + 0 + 100 + 20 + 20 + 10 = 350 (35.0% total CPU).
    // Browser: PID 10 (+120u +30s = 150) + PID 11 (+40u +10s = 50) = 200 ticks -> 20.0%.
    // Idle App: PID 20 (+0) -> 0.0%.
    // System: 350 - 200 = 150 ticks -> 15.0%.
    setProcStat(1200, 100, 600, 8600, 250, 70, 70, 110, /*guest=*/600, /*guestNice=*/60);
    setPidStat(10, "Web ) Content", 420, 80, 1001);
    setPidStat(11, "browser", 140, 30, 1002);
    setPidStat(20, "idle", 500, 100, 1003);

    const auto second = collector.read(u"System"_s, {}, Mode::Scheduled, source);
    QCOMPARE(second.apps.size(), 3);
    QCOMPARE(second.apps[0].id, u"browser"_s);
    QVERIFY(second.apps[0].cpuPercent.has_value());
    QCOMPARE(*second.apps[0].cpuPercent, 20.0);
    QCOMPARE(second.apps[1].id, u"idle"_s);
    QVERIFY(second.apps[1].cpuPercent.has_value());
    QCOMPARE(*second.apps[1].cpuPercent, 0.0);
    QVERIFY(second.apps[2].id.isEmpty());
    QVERIFY(second.apps[2].cpuPercent.has_value());
    QCOMPARE(*second.apps[2].cpuPercent, 15.0);

    // Sample 3 with PssMode::Refresh (resume after hide/minimize) resets the CPU baseline.
    setProcStat(2200, 100, 600, 9600, 250, 70, 70, 110);
    setPidStat(10, "Web ) Content", 920, 80, 1001);
    const auto resumed = collector.read(u"System"_s, {}, Mode::Refresh, source);
    QCOMPARE(resumed.apps.size(), 3);
    for (const auto &app : resumed.apps) {
        QVERIFY(!app.cpuPercent.has_value());
    }

    // Sample 4 after resume computes a fresh delta from Sample 3 (not Sample 2).
    // deltaTotal = 500 (user+50, idle+450), deltaBusy = 50 (10.0%).
    // Browser: PID 10 (+25) -> 5.0%, Idle: 0.0%, System: 5.0%.
    setProcStat(2250, 100, 600, 10050, 250, 70, 70, 110);
    setPidStat(10, "Web ) Content", 945, 80, 1001);
    const auto afterResume = collector.read(u"System"_s, {}, Mode::Scheduled, source);
    QCOMPARE(*afterResume.apps[0].cpuPercent, 5.0);
    QCOMPARE(*afterResume.apps[1].cpuPercent, 0.0);
    QCOMPARE(*afterResume.apps[2].cpuPercent, 5.0);
}

void SystemDataTest::appCpuEdgeCases()
{
    Fixture fixture;
    const auto setProcStat = [&](const QByteArray &line) {
        fixture.file(u"proc/stat"_s, line + '\n');
    };
    const auto setPidStat = [&](int pid, quint64 utime, quint64 stime, quint64 startTime, char state = 'S') {
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (app) " + state
                         + QByteArray(" 0").repeated(10) + ' '
                         + QByteArray::number(utime) + ' ' + QByteArray::number(stime)
                         + QByteArray(" 0").repeated(6) + ' '
                         + QByteArray::number(startTime) + " 0\n");
    };

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    // No systemd user@uid.service: exercise process-fallback path too.
    fixture.proc(42, 1, u"/fixture/editor"_s);
    fixture.pss(42, 300);

    // 1. Baseline + PID reuse (starttime changes) must NOT emit a bogus delta.
    setProcStat("cpu  100 0 100 800 0 0 0 0");
    setPidStat(42, 500, 50, 1000);
    MemoryCollector collector(fixture.paths);
    const auto s1 = collector.read(u"System"_s);
    QCOMPARE(s1.apps.size(), 2);
    QVERIFY(!s1.apps[0].cpuPercent.has_value());
    QVERIFY(!s1.apps[1].cpuPercent.has_value());

    setProcStat("cpu  200 0 100 1700 0 0 0 0"); // deltaTotal=1000, deltaBusy=100
    setPidStat(42, 10, 0, 2000); // New starttime (PID reused)
    const auto s2 = collector.read(u"System"_s);
    QVERIFY(!s2.apps[0].cpuPercent.has_value());
    QCOMPARE(*s2.apps[1].cpuPercent, 10.0);

    // Next sample uses the reused PID's new baseline accurately.
    setProcStat("cpu  250 0 100 2150 0 0 0 0"); // deltaTotal=500, deltaBusy=50
    setPidStat(42, 35, 0, 2000); // +25 ticks -> 5.0%
    const auto s3 = collector.read(u"System"_s);
    QCOMPARE(*s3.apps[0].cpuPercent, 5.0);
    QCOMPARE(*s3.apps[1].cpuPercent, 5.0);

    // 2. Per-PID counter wrap / backward jump -> nullopt (never wrap to huge %), recovers next tick.
    setProcStat("cpu  300 0 100 2600 0 0 0 0"); // deltaTotal=500, deltaBusy=50
    setPidStat(42, 5, 0, 2000); // Backward from 35 to 5
    const auto s4 = collector.read(u"System"_s);
    QVERIFY(!s4.apps[0].cpuPercent.has_value());
    QCOMPARE(*s4.apps[1].cpuPercent, 10.0);

    // 3. System /proc/stat zero delta and counter wrap -> all nullopt, then recovers cleanly.
    const auto s5 = collector.read(u"System"_s); // Same /proc/stat -> deltaTotal=0
    QVERIFY(!s5.apps[0].cpuPercent.has_value());
    QVERIFY(!s5.apps[1].cpuPercent.has_value());

    setProcStat("cpu  10 0 10 80 0 0 0 0"); // Wrapped backward below previous total=3000
    setPidStat(42, 20, 0, 2000);
    const auto s6 = collector.read(u"System"_s);
    QVERIFY(!s6.apps[0].cpuPercent.has_value());
    QVERIFY(!s6.apps[1].cpuPercent.has_value());

    // 4. CPUs going offline (smaller interval) and read skew (app ticks > busy ticks).
    setProcStat("cpu  60 0 10 130 0 0 0 0"); // deltaTotal=100 (e.g., fewer online CPUs), deltaBusy=50
    setPidStat(42, 170, 0, 2000); // +150 exceeds the entire system's 50 busy ticks.
    const auto s7 = collector.read(u"System"_s);
    QCOMPARE(*s7.apps[0].cpuPercent, 50.0);
    QCOMPARE(*s7.apps[1].cpuPercent, 0.0);

    // 5. Missing / malformed /proc/stat invalidates baseline so recovery doesn't diff against stale sample.
    setProcStat("not-cpu 1 2 3 4");
    const auto s8 = collector.read(u"System"_s);
    QVERIFY(!s8.apps[0].cpuPercent.has_value());
    QVERIFY(!s8.apps[1].cpuPercent.has_value());

    setProcStat("cpu  1000 0 0 9000 0 0 0 0");
    setPidStat(42, 200, 0, 2000);
    fixture.file(u"proc/uptime"_s, "30.00 120.00\n");
    const auto s9 = collector.read(u"System"_s); // Fresh baseline after outage
    QVERIFY(!s9.apps[0].cpuPercent.has_value());
    QVERIFY(!s9.apps[1].cpuPercent.has_value());

    // 6. A proven newborn app gets its lifetime ticks. An older PID newly
    //    discovered during this interval does not get lifetime ticks.
    fixture.desktop(u"music"_s, "Music", "Exec=/fixture/music\n");
    fixture.proc(43, 1, u"/fixture/music"_s);
    fixture.pss(43, 200);
    fixture.desktop(u"old"_s, "Old App", "Exec=/fixture/old\n");
    fixture.proc(44, 1, u"/fixture/old"_s);
    fixture.pss(44, 200);
    setProcStat("cpu  1200 0 0 9800 0 0 0 0"); // deltaTotal=1000, deltaBusy=200
    const auto hz = quint64(::sysconf(_SC_CLK_TCK));
    fixture.file(u"proc/uptime"_s, "32.00 128.00\n");
    setPidStat(42, 250, 0, 2000); // +50 -> 5.0%
    setPidStat(43, 80, 0, 31 * hz); // Born between the two samples: 8.0%.
    setPidStat(44, 800, 0, 15 * hz); // Predates the baseline.
    const auto s10 = collector.read(u"System"_s);
    QCOMPARE(s10.apps.size(), 4);
    QCOMPARE(s10.apps[0].id, u"editor"_s);
    QCOMPARE(*s10.apps[0].cpuPercent, 5.0);
    QCOMPARE(s10.apps[1].id, u"music"_s);
    QCOMPARE(*s10.apps[1].cpuPercent, 8.0);
    QVERIFY(!s10.apps[2].cpuPercent.has_value());
    QCOMPARE(*s10.apps[3].cpuPercent, 7.0);

    setProcStat("cpu  1400 0 0 10600 0 0 0 0"); // deltaTotal=1000, deltaBusy=200
    setPidStat(42, 300, 0, 2000); // +50 -> 5.0%
    setPidStat(43, 180, 0, 31 * hz); // +100 -> 10.0%
    const auto s11 = collector.read(u"System"_s);
    QCOMPARE(*s11.apps[0].cpuPercent, 5.0);
    QCOMPARE(*s11.apps[1].cpuPercent, 10.0);
    QCOMPARE(*s11.apps[2].cpuPercent, 0.0);
    QCOMPARE(*s11.apps[3].cpuPercent, 5.0);

    setProcStat("cpu 1400 0 0 10600 500 0 0 0");
    collector.read(u"System"_s);
    setProcStat("cpu 1600 0 0 11400 100 0 0 0"); // Ignore the negative iowait delta.
    setPidStat(42, 340, 0, 2000);
    const auto iowait = collector.read(u"System"_s);
    QCOMPARE(*iowait.apps[0].cpuPercent, 4.0);
    QCOMPARE(*iowait.apps[3].cpuPercent, 16.0);

    setProcStat("cpu 1590 0 0 12400 100 0 0 0"); // Busy rolled back even though total grew.
    const auto rollback = collector.read(u"System"_s);
    for (const auto &app : rollback.apps) {
        QVERIFY(!app.cpuPercent.has_value());
    }
}

void SystemDataTest::appCpuScopeAccounting()
{
    Fixture fixture;
    const auto proc = [&](int pid, int ticks) {
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10)
                         + ' ' + QByteArray::number(ticks) + " 0" + QByteArray(" 0").repeated(6) + " 10\n");
        fixture.pss(pid, 100);
    };
    const auto scopeFile = [&](const QString &unit) {
        return u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cpu.stat"_s
            .arg(fixture.paths.uid).arg(unit);
    };
    const auto primary = u"app-browser-1.scope"_s;
    const auto secondary = u"app-browser-2.scope"_s;
    const auto stat = [&](const QString &unit, quint64 ticks) {
        const auto usec = ticks * 1000000 / quint64(::sysconf(_SC_CLK_TCK));
        fixture.file(scopeFile(unit), "usage_usec " + QByteArray::number(usec) + "\nuser_usec 12\n");
    };

    fixture.desktop(u"browser"_s, "Browser");
    fixture.cgroup(primary, "10\n");
    fixture.cgroup(secondary, "11\n");
    proc(10, 100);
    proc(11, 200);
    stat(primary, 500);
    stat(secondary, 500);
    fixture.file(u"proc/stat"_s, "cpu 1000 0 0 8000 0 0 0 0\n");
    MemoryCollector collector(fixture.paths);
    collector.read(u"System"_s, {}, MemoryCollector::PssMode::Refresh);

    // The second scope is empty after its last worker exits. Both scopes'
    // deltas belong to Browser, even though only PID 10 is still visible.
    fixture.cgroup(secondary, "");
    proc(10, 140);
    stat(primary, 600); // Includes 60 ticks from an exited worker.
    stat(secondary, 550); // Includes 50 ticks from the last worker.
    fixture.file(u"proc/stat"_s, "cpu 1200 0 0 8800 0 0 0 0\n");
    const auto scoped = collector.read(u"System"_s);
    QCOMPARE(scoped.apps.size(), 2);
    QCOMPARE(scoped.apps[0].pids, QSet<QString>{u"10"_s});
    QCOMPARE(*scoped.apps[0].cpuPercent, 15.0);
    QCOMPARE(*scoped.apps[1].cpuPercent, 5.0);

    // Replacing cpu.stat at the same path is a different scope generation.
    // Use the PID delta, plus the unchanged secondary scope's valid delta.
    const auto oldPath = fixture.dir.filePath(scopeFile(primary));
    QVERIFY(QFile::rename(oldPath, oldPath + u".old"_s));
    proc(10, 180);
    stat(primary, 1100);
    stat(secondary, 560);
    fixture.file(u"proc/stat"_s, "cpu 1400 0 0 9600 0 0 0 0\n");
    const auto recreated = collector.read(u"System"_s);
    QCOMPARE(*recreated.apps[0].cpuPercent, 5.0);
    QCOMPARE(*recreated.apps[1].cpuPercent, 15.0);

    fixture.file(scopeFile(primary), "usage_usec unavailable\n");
    proc(10, 210);
    fixture.file(u"proc/stat"_s, "cpu 1600 0 0 10400 0 0 0 0\n");
    const auto unreadable = collector.read(u"System"_s);
    QCOMPARE(*unreadable.apps[0].cpuPercent, 3.0);
    QCOMPARE(*unreadable.apps[1].cpuPercent, 17.0);
}

void SystemDataTest::appCpuSampleBeforePss_data()
{
    appCpuDeltaAndSystem_data();
}

void SystemDataTest::appCpuSampleBeforePss()
{
    QFETCH(bool, shared);
    Fixture fixture;
    const auto stat = [&](int pid, int ticks) {
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10)
                         + ' ' + QByteArray::number(ticks) + " 0" + QByteArray(" 0").repeated(6) + " 10\n");
    };
    for (const auto &id : {u"blocker"_s, u"worker"_s}) {
        const int pid = id == u"blocker"_s ? 10 : 20;
        fixture.desktop(id, id.toUtf8());
        fixture.cgroup(u"app-%1-1.scope"_s.arg(id), QByteArray::number(pid) + '\n');
        stat(pid, 0);
        fixture.pss(pid, 200);
    }
    fixture.file(u"proc/stat"_s, "cpu 1000 0 0 5000 0 0 0 0\n");
    MemoryCollector collector(fixture.paths);
    CpuCollector cpuCollector(fixture.paths, MachineInfo{});
    MemoryCollector::ReadSystemCpu source;
    if (shared)
        source = [&cpuCollector](std::stop_token stop) { return cpuCollector.captureStat(stop); };
    const auto read = [&] { return collector.read(u"System"_s, {}, MemoryCollector::PssMode::Uncached, source); };
    read();
    fixture.file(u"proc/stat"_s, "cpu 1100 0 0 5900 0 0 0 0\n");

    const auto fifo = QFile::encodeName(fixture.dir.filePath(u"proc/10/smaps_rollup"_s));
    QVERIFY(QFile::remove(QFile::decodeName(fifo)));
    QCOMPARE(::mkfifo(fifo, 0600), 0);
    const int writer = ::open(fifo, O_RDWR | O_CLOEXEC);
    QVERIFY(writer >= 0);
    auto closeWriter = qScopeGuard([writer] { ::close(writer); });
    const int watch = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(watch >= 0);
    const auto closeWatch = qScopeGuard([watch] { ::close(watch); });
    QVERIFY(::inotify_add_watch(watch, fifo, IN_OPEN) >= 0);

    MemorySnapshot first;
    std::jthread reader([&] { first = read(); });
    pollfd events{watch, POLLIN, 0};
    const bool reachedPss = ::poll(&events, 1, 3000) == 1 && (events.revents & POLLIN);
    if (reachedPss) {
        // Worker runs after Blocker's PSS read begins. Its ticks belong to the next interval.
        stat(20, 300);
        fixture.file(u"proc/stat"_s, "cpu 1400 0 0 6600 0 0 0 0\n");
    }
    const QByteArray contents = "Pss: 200 kB\n";
    const auto written = ::write(writer, contents.constData(), contents.size());
    if (!reachedPss) {
        ::unlink(fifo);
    }
    closeWriter.dismiss();
    ::close(writer);
    reader.join();
    QVERIFY(reachedPss);
    QCOMPARE(written, contents.size());
    const auto cpu = [](const MemorySnapshot &sample, const QString &id) {
        const auto row = std::ranges::find(sample.apps, id, &AppMemory::id);
        return row != sample.apps.end() ? row->cpuPercent.value_or(-1) : -1;
    };
    QCOMPARE(first.apps.size(), 3);
    QCOMPARE(cpu(first, {}), 10.0);
    QCOMPARE(cpu(first, u"worker"_s), 0.0);

    QVERIFY(QFile::remove(QFile::decodeName(fifo)));
    fixture.pss(10, 200);
    const auto next = read();
    QCOMPARE(cpu(next, {}), 0.0);
    QCOMPARE(cpu(next, u"worker"_s), 30.0);
}

QTEST_GUILESS_MAIN(SystemDataTest)
#include "systemdata-test.moc"
