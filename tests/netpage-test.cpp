// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "netpage.h"
#include "network-fixture.h"
#include "tools/network-preset.h"

#include <QComboBox>
#include <QHelpEvent>
#include <QLabel>
#include <QToolTip>
#include <QTranslator>
#include <QtTest>

#include <algorithm>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr qint64 Start = 240000;

NetworkInventory inventory()
{
    NetworkInventory inventory;
    NetworkAdapter ethernet;
    ethernet.ifindex = 1;
    ethernet.registration = 10;
    ethernet.labelNumber = 1;
    ethernet.model = u"Example Ethernet Controller"_s;
    ethernet.fullModel = u"Example Corporation Ethernet Controller"_s;
    ethernet.connected = true;
    ethernet.adminDown = false;
    ethernet.speedMbps = 2500;
    ethernet.addresses = {{u"192.0.2.9"_s, NetworkAddressKind::IPv4, false, false},
                          {u"192.0.2.10"_s, NetworkAddressKind::IPv4, false, false},
                          {u"2001:db8::9"_s, NetworkAddressKind::IPv6UniqueLocal, false, false}};
    NetworkAdapter spare;
    spare.ifindex = 2;
    spare.labelNumber = 2;
    NetworkAdapter wifi;
    wifi.ifindex = 3;
    wifi.kind = NetworkKind::Wifi;
    wifi.connected = true;
    wifi.adminDown = false;
    inventory.adapters = {ethernet, spare, wifi};
    inventory.defaultIfindex = 1;
    return inventory;
}

QLabel *label(QWidget &page, const char *name)
{
    auto *result = page.findChild<QLabel *>(QString::fromLatin1(name));
    Q_ASSERT(result);
    return result;
}

QString hoverAt(QWidget *graph, qreal fraction)
{
    const QPoint pos(qRound((graph->width() - 1) * fraction), graph->height() / 2);
    QHelpEvent help(QEvent::ToolTip, pos, graph->mapToGlobal(pos));
    QApplication::sendEvent(graph, &help);
    return QToolTip::isVisible() ? QToolTip::text() : QString();
}
}

class NetworkPageTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void mockupAddressesPassFilter()
    {
        NetworkPage page;
        Mockup::NetworkPreview::populate(page, false);
        const auto &preset = page.inventory();

        // Feed the preset's addresses back through the real collector using
        // synthetic RTM_NEWADDR replies and temporary physical adapters.
        NetworkTestFixture::Fixture fixture;
        for (const auto &adapter : preset.adapters) {
            fixture.device(u"mock%1"_s.arg(adapter.ifindex), adapter.ifindex,
                           adapter.kind == NetworkKind::Wifi ? "DEVTYPE=wlan" : "");
            for (const auto &address : adapter.addresses)
                fixture.addresses.append(NetworkTestFixture::addr(adapter.ifindex, address.text.toLatin1().constData()));
        }
        QVERIFY(!fixture.addresses.isEmpty());

        const auto filtered = fixture.collector.readInventory();
        QVERIFY(filtered);
        for (const auto &adapter : preset.adapters) {
            const auto actual = std::ranges::find(filtered->adapters, adapter.ifindex, &NetworkAdapter::ifindex);
            QVERIFY(actual != filtered->adapters.end());
            for (const auto &address : adapter.addresses) {
                const auto match = std::ranges::find(actual->addresses, address.text, &NetworkAddress::text);
                QVERIFY2(match != actual->addresses.end(), qPrintable(address.text));
                QCOMPARE(match->kind, address.kind);
            }
            QCOMPARE(actual->addresses.size(), adapter.addresses.size());
        }
    }

    void switcherAndDetails()
    {
        NetworkPage page;
        page.setLocale(QLocale::c());
        page.resize(548, 450);
        page.show();
        auto *combo = page.findChild<QComboBox *>("networkAdapter");
        auto *empty = label(page, "networkEmpty");
        QCOMPARE(empty->text(), u"No network adapters"_s);
        QVERIFY(empty->isVisible());
        QVERIFY(combo->isHidden() || !combo->isVisible());
        auto entries = inventory();
        page.setInventory(entries);
        QCoreApplication::processEvents();
        QVERIFY(!empty->isVisible());
        QCOMPARE(combo->count(), 3);
        QCOMPARE(combo->itemText(0), u"Ethernet 1"_s);
        QCOMPARE(combo->itemText(1), u"Ethernet 2 (Not connected)"_s);
        QCOMPARE(combo->itemText(2), u"Wi-Fi"_s);
        QCOMPARE(page.selectedIfindex(), 1);
        QCOMPARE(label(page, "networkModel")->text(), entries.adapters[0].model);
        QVERIFY(label(page, "networkModel")->toolTip().contains(entries.adapters[0].fullModel));
        QCOMPARE(label(page, "networkLinkCaption")->text(), u"Link speed"_s);
        QCOMPARE(label(page, "networkLink")->text(), u"2.5 Gbps"_s);
        QCOMPARE(label(page, "networkConnection")->text(), u"Ethernet"_s);
        QCOMPARE(label(page, "networkIPv4")->text(), u"192.0.2.9"_s);
        QVERIFY(label(page, "networkIPv4")->toolTip().contains(u"192.0.2.10"));
        QCOMPARE(label(page, "networkIPv6")->text(), u"2001:db8::9"_s);

        combo->setCurrentIndex(1);
        QVERIFY(label(page, "networkModel")->text().isEmpty());
        for (const auto name : {"networkLink", "networkIPv4", "networkIPv6", "networkReceived", "networkSent",
                                "networkName", "networkBand"})
            QVERIFY2(!label(page, name)->isVisible(), name);
        QVERIFY(!page.findChild<QWidget *>("networkSignal")->isVisible());
        QCOMPARE(label(page, "networkReceive")->text(), u"—"_s);
        QCOMPARE(label(page, "networkSend")->text(), u"—"_s);

        combo->setCurrentIndex(2);
        for (const auto name : {"networkConnection", "networkLink", "networkName", "networkBand"})
            QVERIFY2(!label(page, name)->isVisible(), name);
        WifiDetails details;
        details.generation = WifiGeneration::Wifi6;
        details.signalBars = 3;
        details.signalDbm = -59;
        details.widthMHz = 80;
        details.band = WifiBand::GHz24;
        details.receiveKbps = 1200000;
        details.transmitKbps = 433000;
        page.applyWifi(3, details, u"Example <Station>");
        QCoreApplication::processEvents();
        QCOMPARE(label(page, "networkLinkCaption")->text(), u"Link rate"_s);
        QCOMPARE(label(page, "networkLink")->text(), u"1.2 Gbps / 433 Mbps"_s);
        QVERIFY(label(page, "networkLink")->toolTip().contains(u"Transmit: 433 Mbps"));
        QCOMPARE(label(page, "networkName")->text(), u"Example <Station>"_s);
        QCOMPARE(label(page, "networkConnection")->text(), u"Wi-Fi 6"_s);
        QCOMPARE(label(page, "networkBand")->text(), u"2.4 GHz"_s);
        QVERIFY(label(page, "networkBand")->toolTip().contains(u"80 MHz"));
        const auto *signal = page.findChild<QWidget *>("networkSignal");
        QVERIFY(signal->isVisible());
        QCOMPARE(signal->accessibleName(), u"3 of 4 bars"_s);
        QCOMPARE(signal->toolTip(), u"-59 dBm"_s);

        details.transmitKbps = 5200000;
        page.applyWifi(3, details, {});
        QCOMPARE(label(page, "networkLink")->text(), u"1.2 / 5.2 Gbps"_s);
        QCOMPARE(label(page, "networkName")->text(), u"Hidden network"_s);
        details.receiveKbps.reset();
        page.applyWifi(3, details, {});
        QCOMPARE(label(page, "networkLink")->text(), u"5.2 Gbps"_s);
        page.applyWifi(3, std::nullopt, {});
        QVERIFY(!signal->isVisible());

        entries.adapters.removeLast();
        entries.adapters.front().labelNumber = 0;
        page.setInventory(entries);
        QCOMPARE(page.selectedIfindex(), 1);
        QCOMPARE(combo->itemText(0), u"Ethernet"_s);
        entries.defaultIfindex.reset();
        entries.adapters.front().connected = false;
        entries.adapters.back().connected = true;
        QCOMPARE(selectNetworkAdapter(entries, 3), 2);
        entries.adapters.back().connected = false;
        QCOMPARE(selectNetworkAdapter(entries, 3), 1);
        page.setInventory({});
        QVERIFY(empty->isVisible());
        QVERIFY(!page.findChild<QWidget *>("networkGraph")->isVisible());
    }

    void ratesAndScale()
    {
        NetworkPage page;
        page.setLocale(QLocale::c());
        page.resize(548, 450);
        page.show();
        page.setInventory(inventory());
        QCoreApplication::processEvents();
        constexpr quint64 Tb = 1024ULL * 1024 * 1024 * 1024;
        quint64 received = 3 * Tb / 2, sent = 2 * Tb;
        const auto sample = [&](qint64 offset, quint64 rxDiff, quint64 txDiff, bool seed = false) {
            received += rxDiff;
            sent += txDiff;
            const auto time = std::chrono::milliseconds(Start + offset);
            const std::array<std::optional<NetworkCounters>, 3> readings{NetworkCounters{1, 10, received, sent, time}, {}, {}};
            page.applySample(readings, 2s, seed, false, time.count());
        };
        sample(0, 0, 0, true);
        QCOMPARE(label(page, "networkReceived")->text(), u"1.5 TB"_s);
        QCOMPARE(label(page, "networkSent")->text(), u"2.0 TB"_s);
        QVERIFY(label(page, "networkSent")->toolTip().contains(u"when its driver loaded"));
        QCOMPARE(label(page, "networkGraphScale")->text(), u"100 Kbps"_s);
        sample(2000, 50, 0);
        QCOMPARE(label(page, "networkReceive")->text(), u"0 Kbps"_s);
        QCOMPARE(label(page, "networkSend")->text(), u"0 Kbps"_s);
        sample(4000, 350, 25000);
        QCOMPARE(label(page, "networkReceive")->text(), u"1.4 Kbps"_s);
        QCOMPARE(label(page, "networkGraphScale")->text(), u"200 Kbps"_s);
        sample(6000, 60000, 1000);
        QCOMPARE(label(page, "networkGraphScale")->text(), u"500 Kbps"_s);
        sample(8000, 200000, 1500000);
        QCOMPARE(label(page, "networkGraphScale")->text(), u"10 Mbps"_s);
        auto *graph = page.findChild<QWidget *>("networkGraph");
        const auto tip = hoverAt(graph, 1.);
        QVERIFY(tip.contains(u"0 s ago"));
        QVERIFY(tip.contains(u"Receive: 800 Kbps"));
        QVERIFY(tip.contains(u"Send: 6.0 Mbps"));
        page.showHistoryThrough(Start + 127999);
        QCOMPARE(label(page, "networkGraphScale")->text(), u"10 Mbps"_s);
        page.showHistoryThrough(Start + 128000);
        QCOMPARE(label(page, "networkGraphScale")->text(), u"100 Kbps"_s);
        hoverAt(graph, 1.);
        QTRY_VERIFY(!QToolTip::isVisible());
        const auto pixmap = graph->grab();
        QCOMPARE(pixmap.devicePixelRatio(), page.devicePixelRatioF());
        const auto image = pixmap.toImage();
        QCOMPARE(image.pixel(image.width() / 2, 0), graph->palette().color(QPalette::Mid).rgba());
        if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR"))
            QCOMPARE(pixmap.devicePixelRatio(), 1.5);
    }

    void interruptedRate_data()
    {
        QTest::addColumn<int>("interruption");
        QTest::newRow("failed") << 0;
        QTest::newRow("zero-time") << 1;
        QTest::newRow("negative-time") << 2;
        QTest::newRow("receive-rollback") << 3;
        QTest::newRow("send-rollback") << 4;
        QTest::newRow("registration") << 5;
        QTest::newRow("late") << 6;
        QTest::newRow("suspend") << 7;
        QTest::newRow("stopped-with-seed") << 8;
    }

    void interruptedRate()
    {
        QFETCH(int, interruption);
        NetworkSeries series;
        NetworkCounters counters{1, 10, 20, 30, 1s};
        series.sample(counters, 2s, true, false);
        QVERIFY(series.history.isEmpty() && !series.rates);
        for (int i = 0; i < 2; ++i) {
            counters.sampledAt += 2s;
            counters.receiveBytes += 2000;
            counters.transmitBytes += 500;
            series.sample(counters, 2s, false, false);
        }
        QVERIFY(!series.history.last().breakBefore);
        counters.sampledAt += interruption == 1 ? 0ms : interruption == 2 ? -1ms : interruption == 6 ? 3001ms : 2s;
        if (interruption == 3)
            counters.receiveBytes = 0;
        if (interruption == 4)
            counters.transmitBytes = 0;
        if (interruption == 5)
            ++counters.registration;
        if (interruption == 8)
            series.stop();
        series.sample(interruption ? std::optional(counters) : std::nullopt, 2s,
                      interruption == 8, interruption == 7);
        QCOMPARE(series.history.size(), 2);
        QVERIFY(!series.rates);
        if (!interruption) {
            counters.sampledAt += 2s;
            series.sample(counters, 2s, false, false);
            QCOMPARE(series.history.size(), 2);
            QVERIFY(!series.rates);
        }

        counters.sampledAt += 3s; // The exact 1.5× boundary still produces a point.
        counters.receiveBytes += 3000;
        counters.transmitBytes += 1500;
        series.sample(counters, 2s, false, false);
        QCOMPARE(series.history.size(), 3);
        QVERIFY(series.history.last().breakBefore);
        QCOMPARE(series.history.last().rates.receiveBps, 8000.);
        QCOMPARE(series.history.last().rates.sendBps, 4000.);
        counters.sampledAt += 2s;
        series.sample(counters, 2s, false, false);
        QCOMPARE(series.history.size(), 4);
        QVERIFY(!series.history.last().breakBefore);
    }

    void translatesAndFitsFromCache()
    {
        class Translator final : public QTranslator
        {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *text, const char *, int) const override
            {
                if (qstrcmp(text, "Not connected") == 0 || qstrcmp(text, "Signal strength") == 0)
                    return QString(110, u'W');
                if (qstrcmp(text, "%1 Gbps") == 0)
                    return u"%1 translated Gbps"_s;
                return {};
            }
        } translator;
        NetworkPage page;
        page.resize(548, 460);
        page.setLocale(QLocale::c());
        page.show();
        page.setInventory(inventory());
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        QCoreApplication::processEvents();
        const auto *combo = page.findChild<QComboBox *>("networkAdapter");
        QVERIFY(combo->itemText(1).contains(QString(110, u'W')));
        QCOMPARE(page.width(), 548);
        QCOMPARE(label(page, "networkLink")->accessibleName(), u"2.5 translated Gbps"_s);

        page.setLocale(QLocale(QLocale::German));
        QCOMPARE(label(page, "networkLink")->accessibleName(), u"2,5 translated Gbps"_s);
        auto font = page.font();
        font.setPointSize(font.pointSize() + 2);
        page.setFont(font);
        auto palette = page.palette();
        palette.setColor(QPalette::Highlight, QColor(100, 231, 200));
        page.setPalette(palette);
        QCoreApplication::processEvents();
        QVERIFY(page.minimumSizeHint().width() <= 548);
        QCOMPARE(page.width(), 548);
        QCOMPARE(label(page, "networkLink")->accessibleName(), u"2,5 translated Gbps"_s);
    }
};

QTEST_MAIN(NetworkPageTest)
#include "netpage-test.moc"
