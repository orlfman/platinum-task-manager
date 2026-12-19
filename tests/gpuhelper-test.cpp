// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu/gpuhelper.h"
#include <QProcess>
#include <QtTest>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;

class GpuHelperTest : public QObject
{
    Q_OBJECT
    QTemporaryDir root;
    SystemPaths paths;
    GpuInfo card;
    QString path;
private Q_SLOTS:
    void initTestCase()
    {
        paths.root = root.path();
        card.driver = u"i915"_s;
        card.pciAddress = u"0000:00:02.0"_s;
        path = paths.path(u"usr/lib/ksystemstats_intel_helper"_s);
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake-gpu-helper"_s, path));
    }

    void lookup()
    {
        const auto dirs = QStringList{u"/opt/test"_s, u"/usr/lib"_s, u"/usr/libexec"_s,
                                     u"/usr/lib/arch/libexec"_s, u"/usr/lib64/libexec"_s};
        auto find = [&] { return findGpuHelper(paths, true, dirs.first(), u"arch"_s); };
        QVERIFY(find().isEmpty());
        for (auto it = dirs.crbegin(); it != dirs.crend(); ++it) {
            const auto file = paths.path(it->sliced(1) + u"/ksystemstats_xe_helper"_s);
            QVERIFY(QDir().mkpath(file));
            QVERIFY(find() != file);
            QVERIFY(QDir().rmdir(file));
            QVERIFY(QFile::copy(path, file));
            QVERIFY(QFile::setPermissions(file, QFile::ReadOwner));
            QVERIFY(find() != file);
            QVERIFY(QFile::setPermissions(file, QFile::ReadOwner | QFile::ExeOwner));
            QCOMPARE(find(), file);
            if (it->contains(u"arch"))
                QVERIFY(findGpuHelper(paths, true, dirs.first(), u""_s) != file);
        }
        QCOMPARE(findGpuHelper(paths, false), path);
    }

    void lines()
    {
        HelperStream s;
        QVERIFY(s.append("10|Frequency|1100|Interrupts|2|Render|1|Copy|0|Video|2|Enhance|0\n20|Video|4|Rend"));
        QCOMPARE(s.totals.latest.render.base, 10);
        QVERIFY(s.append("er|5|Extra|9\n30|Render|8|Video|5\n"));
        QCOMPARE(s.totals.first.render.value, 1);
        QCOMPARE(s.totals.latest.render.value, 8);
        for (const auto *bad : {"30|Render|9|Video|5", "29|Video|9|Render|9", "40|Render|7|Video|9",
                 "40|Video|4|Render|8", "40|Render|8", "40|Video|6", "40|Render|9|Render|10|Video|9",
                 "|Render|20|Video|40", "40|Render|-1|Video|8", "40|Render|10|Video|8|Copy",
                 "18446744073709551616|Render|9|Video|6", "40|Render|9|Video|18446744073709551616", ""}) {
            auto copy = s;
            const auto line = QByteArray(bad) + '\n';
            QVERIFY(copy.append(line + line));
            QCOMPARE(copy.bad, 2);
            QCOMPARE(copy.totals.latest.render.base, 30);
            QVERIFY(copy.append("18446744073709551615|Render|18446744073709551615|Video|7\n"));
            QCOMPARE(copy.bad, 0);
            QCOMPARE(copy.totals.latest.render.value, UINT64_MAX);
            QVERIFY(!copy.append(line + line + line));
        }
        HelperStream x;
        x.xe = true;
        QVERIFY(x.append("\n"));
        QVERIFY(x.totals.received);
        QCOMPARE(x.bad, 0);
        QVERIFY(x.append("|Frequency|1200|Render|20\n|Video|50\n"));
        QCOMPARE(x.bad, 1);
        QCOMPARE(x.totals.latest.video.value, 50);
        QVERIFY(x.append("|Render|80\n"));
        QCOMPARE(x.totals.latest.render.value, 100);
        QCOMPARE(x.totals.latest.render.base, 200);
        QCOMPARE(x.totals.latest.video.base, 100);
        for (auto line : {"|Video|101\n", "|Render|101\n", "|Render|2|Render|4\n", "|Render|\n",
                          "|Video|3|Render\n", "|Render|2|Frequency|18446744073709551616\n",
                          "30|Render|8|Video|5\n", "\n", "|Frequency|1500\n", "|Video|3\n"}) {
            auto copy = x;
            auto recover = x;
            QVERIFY(copy.append(line));
            QCOMPARE(copy.bad, 1);
            QCOMPARE(copy.totals.latest.render.base, 200);
            QVERIFY(copy.append(line));
            QVERIFY(!copy.append(line));
            QVERIFY(recover.append(line));
            QVERIFY(recover.append("|Render|0\n"));
            QCOMPARE(recover.bad, 0);
        }
        QVERIFY(s.append(QByteArray(4096, 'x')));
        QVERIFY(!s.append("x"));
        QVERIFY(!x.append(QByteArray(65537, 'x')));
    }

    void failure_data()
    {
        QTest::addColumn<QByteArray>("mode");
        for (auto name : {"missing","denied","exit","error","silent","stall","bad","long","flood"})
            QTest::newRow(name) << QByteArray(name);
    }
    void failure()
    {
        QFETCH(QByteArray, mode);
        qputenv("PTM_TEST_HELPER", mode);
        GpuHelper owner;
        QSignalSpy failed(&owner, &GpuHelper::failed);
        auto file = path;
        if (mode == "missing")
            file += u".missing";
        if (mode == "denied") {
            file += u".denied";
            QVERIFY(QFile::copy(path, file));
            QVERIFY(QFile::setPermissions(file, QFile::ReadOwner));
        }
        owner.start(file, card);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 8500);
        QVERIFY(!owner.running());
        QTRY_VERIFY(owner.findChildren<QProcess *>().isEmpty());
    }

    void restart()
    {
        GpuHelper owner;
        QSignalSpy failed(&owner, &GpuHelper::failed);
        qputenv("PTM_TEST_HELPER", "ignore");
        owner.start(path, card);
        owner.stop(); // Still starting.
        owner.start(path, card);
        QTRY_VERIFY(owner.totals().received);
        const auto old = owner.totals().start;
        owner.stop();
        qputenv("PTM_TEST_HELPER", "half");
        owner.start(path, card);
        QVERIFY(owner.totals().start > old);
        QTRY_VERIFY(owner.totals().received);
        QTest::qSleep(6200);
        QTRY_VERIFY(owner.totals().latest.render.base >= 5000000000ULL);
        QTest::qWait(1100);
        QVERIFY(owner.running());
        owner.stop();
        QTRY_VERIFY(owner.findChildren<QProcess *>().isEmpty());
        QCOMPARE(failed.size(), 0);
    }

    void closedPipe()
    {
        // A separate owner exits without running destructors. Reap its
        // orphan here instead of relying on the desktop session's init.
        if (qEnvironmentVariableIsSet("PTM_TEST_ABRUPT_EXIT")) {
            qputenv("PTM_TEST_HELPER", "fast");
            GpuHelper owner;
            owner.start(path, card);
            QTRY_VERIFY(owner.totals().received);
            _exit(17);
        }
        QCOMPARE(prctl(PR_SET_CHILD_SUBREAPER, 1), 0);
        const auto restore = qScopeGuard([] { prctl(PR_SET_CHILD_SUBREAPER, 0); });
        QProcess parent;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(u"PTM_TEST_ABRUPT_EXIT"_s, u"1"_s);
        env.insert(u"TMPDIR"_s, root.path()); // Parent owns cleanup after _exit.
        parent.setProcessEnvironment(env);
        parent.start(QCoreApplication::applicationFilePath(), {u"closedPipe"_s});
        QVERIFY(parent.waitForFinished(5000));
        QCOMPARE(parent.exitCode(), 17);
        int status = 0;
        pid_t child = 0;
        for (int i = 0; i < 100 && !child; ++i) {
            child = waitpid(-1, &status, WNOHANG);
            if (!child)
                QTest::qWait(20);
        }
        QVERIFY(child > 0);
        QVERIFY(WIFSIGNALED(status));
        QCOMPARE(WTERMSIG(status), SIGPIPE);
    }

    void quit()
    {
        qputenv("PTM_TEST_HELPER", "ignore");
        for (int count : {1, 3}) {
            auto owner = std::make_unique<GpuHelper>();
            QList<qint64> children;
            for (int i = 0; i < count; ++i) {
                owner->stop();
                owner->start(path, card);
                QTRY_VERIFY(owner->totals().received);
                children.append(owner->findChildren<QProcess *>().last()->processId());
            }
            QElapsedTimer elapsed;
            elapsed.start();
            owner.reset();
            QVERIFY(elapsed.elapsed() < 2500);
            for (auto pid : children) {
                QVERIFY(pid > 0);
                QCOMPARE(waitpid(pid, nullptr, WNOHANG), -1);
                QCOMPARE(errno, ECHILD);
            }
        }
    }
};

QTEST_GUILESS_MAIN(GpuHelperTest)
#include "gpuhelper-test.moc"
