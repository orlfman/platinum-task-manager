// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memdata.h"
#include "mempage.h"

#include <QHelpEvent>
#include <QLabel>
#include <QToolTip>
#include <QtTest>

using namespace About;
using namespace Qt::StringLiterals;

class MemoryPageTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void fixedHistory()
    {
        MemoryHistory history;
        for (int i = 0; i <= MemoryHistory::Capacity; ++i)
            history.append({i * 499, 45, false, 500});
        QCOMPARE(history.size(), 241);
        QCOMPARE(history[0].timeMs, 499);
        QCOMPARE(history.last().timeMs, 120259);
        history.append({120259 + MemoryHistory::SpanMs, 70, true, 2000});
        QCOMPARE(history.size(), 1);
        QCOMPARE(history.last().inUseKib, 70);
        QVERIFY(history.last().breakBefore);

        MemoryHistory exact;
        for (int i = 0; i <= 60; ++i)
            exact.append({i * 2000, 45, false, 2000});
        QCOMPARE(exact.size(), 60);
        QCOMPARE(exact[0].timeMs, 2000);
    }

    void readingAndScale()
    {
        MemoryHistory history;
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        auto *heading = page.findChild<QLabel *>(u"memoryHeadingValue"_s);
        auto *scale = page.findChild<QLabel *>(u"memoryGraphScale"_s);
        QVERIFY(heading && scale);
        QCOMPARE(heading->text(), u"Reading…"_s);
        QCOMPARE(scale->text(), u"—"_s);
        MemoryPageSnapshot snapshot;
        snapshot.meminfo.summary.total = 65065664;
        snapshot.installedKib = 64 * 1048576ULL;
        snapshot.moduleType = u"DDR5"_s;
        page.setSnapshot(snapshot, 2000);
        QCOMPARE(heading->text(), u"64 GB DDR5"_s);
        QCOMPARE(scale->text(), u"62.1 GB"_s);
        QVERIFY(heading->toolTip().contains(u"67108864"_s));

        snapshot.moduleType.clear();
        page.setSnapshot(snapshot, 3000);
        QCOMPARE(heading->text(), u"64 GB"_s);
        snapshot.installedKib.reset();
        page.setSnapshot(snapshot, 4000);
        QCOMPARE(heading->text(), u"62.1 GB"_s);
        QVERIFY(heading->toolTip().contains(u"Usable memory"_s));
        page.setLocale(QLocale(QLocale::German, QLocale::Germany));
        QCOMPARE(heading->text(), u"62,1 GB"_s);
        QCOMPARE(scale->text(), u"62,1 GB"_s);
        QVERIFY(scale->toolTip().contains(u"65.065.664"_s));
    }

    void returningDoesNotRewindASeed()
    {
        MemoryHistory history;
        history.append({2000, 768 * 1024, false, 2000});
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        auto *scale = page.findChild<QLabel *>(u"memoryGraphScale"_s);
        MemoryPageSnapshot snapshot;
        snapshot.meminfo.summary.total = 2 * 1048576ULL;
        page.setSnapshot(snapshot, 2500);
        QCOMPARE(scale->text(), u"2.0 GB"_s);
        page.showHistoryThrough(2000, 1048576);
        QCOMPARE(scale->text(), u"2.0 GB"_s);
        history.append({4000, 384 * 1024, false, 2000});
        page.showHistoryThrough(4000, 1048576);
        QCOMPARE(scale->text(), u"1.0 GB"_s);
        QVERIFY(page.findChild<QWidget *>(u"memoryGraph"_s)->accessibleDescription().contains(u"Current 384.0 MB"_s));
    }

    void graphHoverAndResize()
    {
        MemoryHistory history;
        constexpr qint64 end = 124000;
        history.append({end - 120000, 100 * 1024, false, 2000});
        history.append({end - 2500, 200 * 1024, false, 2000});
        history.append({end - 1500, 250 * 1024, true, 500});
        history.append({end - 1000, 264 * 1024, false, 500});
        history.append({end - 500, 280 * 1024, false, 500});
        history.append({end, 314 * 1024, false, 500});
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        page.resize(980, 480);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        MemoryPageSnapshot snapshot;
        snapshot.meminfo.summary.total = 1024 * 1024;
        page.setView(snapshot, history, end);
        auto *graph = page.findChild<QWidget *>(u"memoryGraph"_s);
        QVERIFY(graph);
        QVERIFY(graph->accessibleDescription().contains(u"minimum 200.0 MB"_s));
        const auto tip = [graph](qint64 msAgo) {
            const int x = qRound((1 - msAgo / 120000.) * (graph->width() - 1));
            const QPoint local(x, graph->height() / 2);
            QHelpEvent event(QEvent::ToolTip, local, graph->mapToGlobal(local));
            QApplication::sendEvent(graph, &event);
            return QToolTip::text();
        };
        QVERIFY(tip(500).contains(u"0.5 s ago: 280.0 MB"_s));
        QVERIFY(tip(0).contains(u"321536 KiB"_s));
        QVERIFY(tip(2100).contains(u"3 s ago: 200.0 MB"_s));
        tip(1980);
        QTRY_VERIFY(!QToolTip::isVisible());
        tip(120000);
        QVERIFY(!QToolTip::isVisible());

        const auto before = graph->grab().toImage();
        QPalette palette = page.palette();
        palette.setColor(QPalette::Highlight, Qt::red);
        page.setPalette(palette);
        QVERIFY(graph->grab().toImage() != before);
        auto font = page.font();
        font.setPixelSize(24);
        page.setFont(font);
        page.resize(740, 600);
        QTRY_COMPARE(graph->width(), page.width());
        QVERIFY(tip(500).contains(u"0.5 s ago: 280.0 MB"_s));
    }
};

QTEST_MAIN(MemoryPageTest)
#include "mempage-test.moc"
