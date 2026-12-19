// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory/memdata.h"
#include "memory/mempage.h"
#include "ui/labeltips_p.h"
#include "tools/memory-preset.h"

#include <QHelpEvent>
#include <QLabel>
#include <QScopeGuard>
#include <QTranslator>
#include <QVBoxLayout>

#include <cerrno>
#include <QToolTip>
#include <QtTest>

using namespace About;
using namespace Qt::StringLiterals;

namespace
{
// Over a label's text, where its tooltip shows (labeltips_p.h); the
// centre of anything else.
QPoint textCenter(QWidget *widget)
{
    const auto *label = qobject_cast<QLabel *>(widget);
    return label ? labelTextArea(label).center() : widget->rect().center();
}
}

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
    void detailValuesAndSources()
    {
        MemoryHistory history;
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        page.resize(750, 530);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        QCOMPARE(value(page, "InUse")->text(), u"Reading…"_s);
        QCOMPARE(value(page, "Pressure")->text(), u"Reading…"_s);
        QVERIFY(value(page, "Speed")->isHidden());

        auto snapshot = About::Mockup::memorySnapshot();
        snapshot.meminfo.gpuActive = 77777;
        snapshot.meminfo.gpuReclaim = 88888;
        snapshot.meminfo.shmem = 42000;
        snapshot.hugePagesKib = 1048576;
        snapshot.zfsArcPresent = true;
        page.setSnapshot(snapshot, 2000);
        QCOMPARE(value(page, "InUse")->text(), u"8.0 GB (1.7 MB)"_s);
        QCOMPARE(value(page, "Available")->text(), u"54.1 GB"_s);
        QCOMPARE(value(page, "Committed")->text(), u"24.3 GB"_s);
        QCOMPARE(value(page, "Cached")->text(), u"45.5 GB"_s);
        QCOMPARE(value(page, "KernelReclaimable")->text(), u"1.4 GB"_s);
        QCOMPARE(value(page, "KernelUnreclaimable")->text(), u"508.0 MB"_s);
        QCOMPARE(value(page, "Swap")->text(), u"3.8 MB of 78.0 GB"_s);
        QCOMPARE(value(page, "Pressure")->text(), u"0.0%"_s);
        QCOMPARE(value(page, "Speed")->text(), u"6000 MT/s"_s);
        QCOMPARE(value(page, "Slots")->text(), u"2 of 4"_s);
        QCOMPARE(value(page, "FormFactor")->text(), u"DIMM"_s);
        QCOMPARE(value(page, "Reserved")->text(), u"1.9 GB"_s);
        QCOMPARE(value(page, "DimmTemperature")->text(), u"36 °C"_s);
        QVERIFY(hover(value(page, "InUse")).contains(u"1802240 bytes"_s));
        QVERIFY(QToolTip::text().contains(u"824320 bytes"_s));
        QVERIFY(QToolTip::text().contains(u"3989504 bytes"_s));
        QVERIFY(QToolTip::text().contains(u"2.2 : 1"_s));
        QVERIFY(QToolTip::text().contains(u"77777 KiB"_s));
        QVERIFY(QToolTip::text().contains(u"88888 KiB"_s));
        QVERIFY(QToolTip::text().contains(u"1048576 KiB"_s));
        QVERIFY(QToolTip::text().contains(u"ZFS ARC"_s));
        QVERIFY(hover(value(page, "Available")).contains(u"56677056 KiB"_s));
        QVERIFY(hover(value(page, "Cached")).contains(u"reclaimable slab"_s));
        QVERIFY(QToolTip::text().contains(u"42000 KiB"_s));
        QVERIFY(hover(value(page, "KernelReclaimable")).contains(u"1468006 KiB"_s));
        QVERIFY(hover(value(page, "KernelUnreclaimable")).contains(u"64288 KiB"_s));
        QVERIFY(QToolTip::text().contains(u"allocated directly by drivers"_s));
        QVERIFY(hover(value(page, "Swap")).contains(u"65009000 KiB"_s));
        QVERIFY(QToolTip::text().contains(u"3896 KiB"_s));
        QVERIFY(QToolTip::text().contains(u"zram0 effective ratio: 2.2 : 1"_s));
        QVERIFY(hover(value(page, "Pressure")).contains(u"60 s 0.02%"_s));
        QVERIFY(QToolTip::text().contains(u"Full: 10 s 0.01%"_s));
        QVERIFY(QToolTip::text().contains(u"all non-idle tasks"_s));
        QVERIFY(hover(value(page, "Speed")).contains(u"DIMM B2: 6000 MT/s (rated 6400 MT/s)"_s));
        QVERIFY(hover(value(page, "Slots")).contains(u"EX32-6400"_s));
        QVERIFY(QToolTip::text().contains(u"Rank 2"_s));
        QVERIFY(QToolTip::text().contains(u"1.35 V"_s));
        QVERIFY(hover(value(page, "Reserved")).contains(u"integrated graphics"_s));
        QVERIFY(hover(value(page, "DimmTemperature")).contains(u"hwmon10 (24-0052): 34.25 °C"_s));

        snapshot.dimms[0] = {u"hwmon9"_s, u"24-0050"_s, {}, 3, ETIMEDOUT};
        snapshot.hottestDimmDegrees = 34;
        page.setSnapshot(snapshot, 3000);
        QCOMPARE(value(page, "DimmTemperature")->text(), u"34 °C"_s);
        QVERIFY(QToolTip::text().contains(u"sensor timed out"_s));
        QVERIFY(QToolTip::text().contains(u"hwmon10 (24-0052): 34.25 °C"_s));
        page.setSnapshot(snapshot, 3500);
        QCOMPARE(value(page, "DimmTemperature")->text(), u"34 °C"_s);

        snapshot = About::Mockup::memorySnapshot(true);
        snapshot.meminfo.sUnreclaim.reset();
        snapshot.kernelUnreclaimable.reset();
        page.setSnapshot(snapshot, 4000);
        QCOMPARE(value(page, "InUse")->text(), u"8.0 GB (0 MB)"_s);
        QCOMPARE(value(page, "Swap")->text(), u"None"_s);
        for (auto name : {"KernelUnreclaimable", "Pressure", "Speed", "Slots", "FormFactor", "Reserved", "DimmTemperature"}) {
            auto *label = value(page, name);
            QVERIFY(label->isHidden());
            QVERIFY(page.findChild<QLabel *>(label->objectName() + u"Caption"_s)->isHidden());
        }
    }

    void commitAndCompressionVariants()
    {
        MemoryHistory history;
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        page.resize(750, 530);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        auto snapshot = About::Mockup::memorySnapshot(true);
        for (int mode : {0, 1, 2}) {
            for (const std::optional<quint64> limit : {std::optional<quint64>{}, std::optional<quint64>{0},
                                                     std::optional<quint64>{1048576 * 30ULL}}) {
                snapshot.overcommit = mode;
                snapshot.meminfo.commitLimit = limit;
                snapshot.commitLimitEnforced = mode == 2 && limit.value_or(0);
                page.setSnapshot(snapshot, 2000);
                QCOMPARE(value(page, "Committed")->text(),
                         snapshot.commitLimitEnforced ? u"24.3 GB / 30.0 GB"_s : u"24.3 GB"_s);
                const auto tip = hover(value(page, "Committed"));
                if (mode != 2)
                    QVERIFY(tip.contains(u"not enforced"_s));
                else if (snapshot.commitLimitEnforced)
                    QVERIFY(tip.contains(u"(enforced)"_s));
                else
                    QVERIFY(tip.contains(u"No nonzero commit limit"_s));
                if (limit)
                    QVERIFY(tip.contains(QString::number(*limit) + u" KiB"_s));
            }
        }

        snapshot.meminfo.swapTotal = 1048576;
        snapshot.swapUsedKib = 2048;
        snapshot.swaps = SwapDevices{{u"/dev/test-swap"_s, u"partition"_s, 1048576, 2048}};
        page.setSnapshot(snapshot, 3000);
        QCOMPARE(value(page, "Swap")->text(), u"2.0 MB of 1.0 GB"_s);
        QVERIFY(hover(value(page, "Swap")).contains(u"/dev/test-swap"_s));
        QVERIFY(!QToolTip::text().contains(u"ratio"_s));

        snapshot.meminfo.zswap = 1536;
        snapshot.meminfo.zswapped = 1000;
        snapshot.compressed = {1048576, 0, 1572864};
        snapshot.zram = {{u"zram1"_s, false, ZramStats{5000, 3000, 8096}}};
        page.setSnapshot(snapshot, 4000);
        auto tip = hover(value(page, "InUse"));
        QVERIFY(tip.contains(u"Zswap pool RAM: 1.5 MB (1536 KiB"_s));
        QVERIFY(tip.contains(u"0.7 : 1"_s));
        QVERIFY(tip.contains(u"zram1 (not swap)"_s));
        QVERIFY(!hover(value(page, "Swap")).contains(u"zram1"_s));
        snapshot.compressed = {1048575, 0, 1572864};
        page.setSnapshot(snapshot, 5000);
        QVERIFY(!hover(value(page, "InUse")).contains(u"Effective ratio"_s));
    }

    void compositionFromCollector()
    {
        QTemporaryDir fixture;
        QVERIFY(fixture.isValid());
        QVERIFY(QDir().mkpath(fixture.filePath(u"proc"_s)));
        auto write = [&](const QByteArray &contents) {
            QFile file(fixture.filePath(u"proc/meminfo"_s));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(contents), contents.size());
        };
        SystemPaths paths;
        paths.root = fixture.path();
        MemoryReaders readers(paths);
        MemoryPageCollector collector(readers);
        MemoryHistory history;
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        page.resize(660, 550);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        auto *bar = page.findChild<QWidget *>(u"memoryCompositionBar"_s);
        QVERIFY(bar);

        write("MemTotal: 102400 kB\nMemFree: 30720 kB\nDirty: 1024 kB\nWriteback: 2048 kB\n");
        auto snapshot = collector.sample();
        QVERIFY(snapshot);
        page.setSnapshot(*snapshot, 2000);
        QCOMPARE(value(page, "InUse")->text(), u"70.0 MB (0 MB)"_s);
        QCOMPARE(value(page, "Available")->text(), u"30.0 MB"_s);
        QVERIFY(hover(bar, QPoint(bar->width() - 1, bar->height() / 2)).contains(u"30720 KiB"_s));
        QVERIFY(!QToolTip::text().contains(u"Reported MemFree"_s));

        write("MemTotal: 102400 kB\nMemFree: 40960 kB\nMemAvailable: 30720 kB\nDirty: 1024 kB\n");
        snapshot = collector.sample();
        QVERIFY(snapshot);
        page.setSnapshot(*snapshot, 4000);
        QVERIFY(hover(bar, QPoint(bar->width() - 1, bar->height() / 2)).contains(u"Reported MemFree: 40.0 MB"_s));
        QVERIFY(QToolTip::text().contains(u"40960 KiB"_s));
        QVERIFY(bar->accessibleDescription().contains(u"Free: 30.0 MB"_s));
    }

    void compositionPixels()
    {
        MemoryHistory history;
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        page.resize(900, 550);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        auto *bar = page.findChild<QWidget *>(u"memoryCompositionBar"_s);
        QVERIFY(bar);
        MemoryPageSnapshot snapshot;
        snapshot.meminfo.summary = {1048576, 262144, 786432};
        snapshot.inUse = snapshot.modified = snapshot.standby = snapshot.free = 262144;
        page.setSnapshot(snapshot, 2000);
        QCOMPARE(bar->accessibleName(), u"Memory composition"_s);
        for (const int width : {101, 147, 300, 591}) {
            bar->setFixedWidth(width);
            QCoreApplication::processEvents();
            const auto pixmap = bar->grab();
            const auto image = pixmap.toImage();
            QCOMPARE(image.width(), qRound(width * pixmap.devicePixelRatio()));
            const int y = image.height() / 2;
            QList<QRgb> colors;
            for (int i = 0; i < 4; ++i) {
                const auto begin = qRound(i * image.width() / 4.0);
                const auto end = qRound((i + 1) * image.width() / 4.0);
                const auto color = image.pixel((begin + end) / 2, y);
                QVERIFY(!colors.contains(color));
                colors << color;
                for (int x = begin; x < end; ++x)
                    QCOMPARE(image.pixel(x, y), color);
            }
        }
        const auto y = bar->height() / 2;
        QVERIFY(hover(bar, {bar->width() / 8, y}).contains(u"In use: 256.0 MB"_s));
        QVERIFY(hover(bar, {3 * bar->width() / 8, y}).contains(u"waiting to be written"_s));
        QVERIFY(hover(bar, {5 * bar->width() / 8, y}).contains(u"after keeping its reserve"_s));
        QVERIFY(QToolTip::text().contains(u"Modified as part of Available"_s));
        QVERIFY(hover(bar, {7 * bar->width() / 8, y}).contains(u"Free: 256.0 MB"_s));

        snapshot.inUse = 1048575;
        snapshot.modified = 1;
        snapshot.standby = snapshot.free = 0;
        snapshot.meminfo.summary.free = 8;
        page.setSnapshot(snapshot, 4000);
        QVERIFY(hover(bar, {bar->width() - 23, y}).contains(u"Modified: &lt; 0.1 MB (1 KiB"_s));
        QVERIFY(hover(bar, {bar->width() - 10, y}).contains(u"Standby: 0 MB"_s));
        QVERIFY(hover(bar, {bar->width() - 2, y}).contains(u"Free: 0 MB"_s));
        QVERIFY(QToolTip::text().contains(u"8 KiB"_s));
    }

    void modulesAndPrivacy()
    {
        MemoryHistory history;
        MemoryPage page(history);
        page.setLocale(QLocale::c());
        page.resize(750, 530);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        auto snapshot = About::Mockup::memorySnapshot();
        const MemoryProperties properties{
            {u"MEMORY_DEVICE_0_SIZE"_s, u"34359738368"_s},
            {u"MEMORY_DEVICE_0_TYPE"_s, u"DDR5"_s},
            {u"MEMORY_DEVICE_0_LOCATOR"_s, u"DIMM A2"_s},
            {u"MEMORY_DEVICE_0_FORM_FACTOR"_s, u"DIMM"_s},
            {u"MEMORY_DEVICE_0_CONFIGURED_SPEED_MTS"_s, u"5200"_s},
            {u"MEMORY_DEVICE_0_SPEED_MTS"_s, u"6000"_s},
            {u"MEMORY_DEVICE_0_CONFIGURED_VOLTAGE"_s, u"1.2"_s},
            {u"MEMORY_DEVICE_0_SERIAL_NUMBER"_s, u"OMIT-PRIVATE-SERIAL"_s},
            {u"MEMORY_DEVICE_0_ASSET_TAG"_s, u"OMIT-PRIVATE-ASSET"_s},
            {u"MEMORY_DEVICE_1_SIZE"_s, u"34359738368"_s},
            {u"MEMORY_DEVICE_1_TYPE"_s, u"DDR4"_s},
            {u"MEMORY_DEVICE_1_LOCATOR"_s, u"DIMM B2"_s},
            {u"MEMORY_DEVICE_1_FORM_FACTOR"_s, u"SODIMM"_s},
            {u"MEMORY_DEVICE_1_SPEED_MTS"_s, u"5600"_s},
            {u"MEMORY_DEVICE_1_MANUFACTURER"_s, u"  <BAD INDEX> "_s},
            {u"MEMORY_DEVICE_1_PART_NUMBER"_s, u"Unknown"_s},
            {u"MEMORY_DEVICE_2_PRESENT"_s, u"0"_s},
            {u"MEMORY_DEVICE_3_PRESENT"_s, u"0"_s},
        };
        snapshot.modules = parseMemoryModules(properties);
        QCOMPARE(snapshot.modules.size(), 4);
        snapshot.moduleType.clear();
        snapshot.formFactors = {u"DIMM"_s, u"SODIMM"_s};
        snapshot.speedMts = 5200;
        page.setSnapshot(snapshot, 2000);
        QCOMPARE(value(page, "FormFactor")->text(), u"DIMM, SODIMM"_s);
        QCOMPARE(value(page, "Speed")->text(), u"5200 MT/s"_s);
        const auto speeds = hover(value(page, "Speed"));
        QVERIFY(speeds.contains(u"DIMM A2: 5200 MT/s (rated 6000 MT/s)"_s));
        QVERIFY(speeds.contains(u"DIMM B2: 5600 MT/s"_s));
        const auto slotsTip = hover(value(page, "Slots"));
        QVERIFY(slotsTip.contains(u"DDR5"_s) && slotsTip.contains(u"DDR4"_s));
        QVERIFY(slotsTip.contains(u"1.20 V"_s));
        QVERIFY(!slotsTip.contains(u"BAD INDEX"_s) && !slotsTip.contains(u"Unknown"_s));
        QVERIFY(!slotsTip.contains(u"OMIT-PRIVATE-"_s));
        for (auto *widget : page.findChildren<QWidget *>()) {
            const auto *label = qobject_cast<QLabel *>(widget);
            for (const auto &text : {widget->toolTip(), widget->accessibleName(), widget->accessibleDescription(),
                                     label ? label->text() : QString()})
                QVERIFY(!text.contains(u"OMIT-PRIVATE-"_s));
        }
    }

    void cachedLanguagesAndLocale()
    {
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        MemoryHistory history;
        auto *page = new MemoryPage(history);
        layout->addWidget(page);
        page->setLocale(QLocale::c());
        window.resize(700, 560);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        page->setSnapshot(About::Mockup::memorySnapshot(), 2000);
        auto *slotLabel = value(*page, "Slots");
        auto *pressure = value(*page, "Pressure");
        QCOMPARE(slotLabel->text(), u"2 of 4"_s);
        QVERIFY(hover(slotLabel).contains(u"1.35 V"_s));

        class Translator : public QTranslator
        {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *source, const char *, int) const override
            {
                if (qstrcmp(source, "Slots used") == 0)
                    return u"Translated slots"_s;
                if (qstrcmp(source, "%1 of %2") == 0)
                    return u"%1 from %2"_s;
                if (qstrcmp(source, "Rank %1") == 0)
                    return u"Translated rank %1"_s;
                if (qstrcmp(source, "Kernel unreclaimable") == 0)
                    return u"Kernel unreclaimable Kernel unreclaimable"_s;
                return {};
            }
        } translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        QTRY_COMPARE(slotLabel->text(), u"2 from 4"_s);
        QCOMPARE(slotLabel->accessibleName(), u"Translated slots"_s);
        QVERIFY(QToolTip::text().contains(u"Translated rank 2"_s));
        page->setLocale(QLocale(QLocale::German, QLocale::Germany));
        QCOMPARE(pressure->text(), u"0,0%"_s);
        QVERIFY(QToolTip::text().contains(u"1,35 V"_s));

        auto *bar = page->findChild<QWidget *>(u"memoryCompositionBar"_s);
        QVERIFY(hover(bar).contains(u"GB"_s));
        page->setLocale(QLocale::c());
        QVERIFY(QToolTip::text().contains(u".0 GB"_s));
        page->hide();
        page->setLocale(QLocale(QLocale::German, QLocale::Germany));
        QVERIFY(QCoreApplication::removeTranslator(&translator));
        QTRY_COMPARE(slotLabel->text(), u"2 of 4"_s);
        QCOMPARE(value(*page, "InUse")->text(), u"8,0 GB (1,7 MB)"_s);
        page->show();
        QVERIFY(hover(slotLabel).contains(u"1,35 V"_s));

        window.hide();
        page->setLocale(QLocale::c());
        QVERIFY(QCoreApplication::installTranslator(&translator));
        QTRY_COMPARE(slotLabel->text(), u"2 from 4"_s);
        QCOMPARE(pressure->text(), u"0.0%"_s);
        window.resize(538, 550);
        window.show();
        QTRY_COMPARE(page->width(), 516);
        QVERIFY(hover(slotLabel).contains(u"Translated rank 2"_s));
        const auto *caption = page->findChild<QLabel *>(u"memoryKernelUnreclaimableCaption"_s);
        const auto *neighbor = page->findChild<QLabel *>(u"memoryKernelReclaimableCaption"_s);
        QVERIFY(caption && neighbor);
        QVERIFY(caption->height() >= 2 * caption->fontMetrics().height());
        QVERIFY(!caption->geometry().intersects(neighbor->geometry()));
        QVERIFY(page->minimumSizeHint().width() <= page->width());
    }

    void unchangedTickDoesNotLayoutOrPaintDetails()
    {
        struct Counter : QObject {
            int layouts = 0, paints = 0;
            QObject *page = nullptr;
            bool eventFilter(QObject *object, QEvent *event) override
            {
                layouts += event->type() == QEvent::LayoutRequest;
                paints += object != page && event->type() == QEvent::Paint;
                return QObject::eventFilter(object, event);
            }
        } counter;
        MemoryHistory history;
        MemoryPage page(history);
        page.resize(700, 550);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        const auto snapshot = About::Mockup::memorySnapshot();
        page.setSnapshot(snapshot, 2000);
        QTest::qWait(20);
        counter.page = &page;
        page.installEventFilter(&counter);
        auto *details = page.findChild<QWidget *>(u"memoryDetails"_s);
        QVERIFY(details);
        details->installEventFilter(&counter);
        for (auto *child : details->findChildren<QWidget *>())
            child->installEventFilter(&counter);
        page.setSnapshot(snapshot, 4000);
        QTest::qWait(20);
        QCOMPARE(counter.layouts, 0);
        QCOMPARE(counter.paints, 0);
    }

private:
    static QLabel *value(MemoryPage &page, const char *name)
    {
        return page.findChild<QLabel *>(u"memory"_s + QLatin1StringView(name));
    }

    static QString hover(QWidget *widget, QPoint point = {-1, -1})
    {
        if (point.x() < 0)
            point = textCenter(widget);
        QHelpEvent event(QEvent::ToolTip, point, widget->mapToGlobal(point));
        QApplication::sendEvent(widget, &event);
        return QToolTip::text();
    }
};

QTEST_MAIN(MemoryPageTest)
#include "mempage-test.moc"
