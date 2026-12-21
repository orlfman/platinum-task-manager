// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "network/netpage.h"
#include "ui/graphcolors_p.h"
#include "ui/labeltips_p.h"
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

// One translucent fill over `under`, as Qt's SourceOver gives it, within
// rounding (see near()).
QColor over(QColor under, QColor fill)
{
    const auto mix = [&](int below, int above) { return (above * fill.alpha() + below * (255 - fill.alpha()) + 127) / 255; };
    return QColor(mix(under.red(), fill.red()), mix(under.green(), fill.green()), mix(under.blue(), fill.blue()));
}

bool near(QColor a, QColor b)
{
    return std::abs(a.red() - b.red()) <= 2 && std::abs(a.green() - b.green()) <= 2 && std::abs(a.blue() - b.blue()) <= 2;
}

// A theme change the usual way: another window (System Settings) is in
// front when the palette changes, then this page is activated again.
bool setPaletteWhileInactive(QWidget &page, QColor accent, QColor grid)
{
    QWidget other;
    other.show();
    other.activateWindow();
    if (!QTest::qWaitForWindowActive(&other) || page.isActiveWindow())
        return false;
    auto palette = page.palette();
    palette.setColor(QPalette::Active, QPalette::Highlight, accent);
    palette.setColor(QPalette::Inactive, QPalette::Highlight, QColor(0xcc, 0xcc, 0xcc));
    palette.setColor(QPalette::Active, QPalette::Mid, grid);
    palette.setColor(QPalette::Inactive, QPalette::Mid, QColor(0xee, 0xee, 0xee));
    page.setPalette(palette);
    const auto *graph = page.findChild<QWidget *>("networkGraph");
    if (graph->palette().currentColorGroup() != QPalette::Inactive)
        return false;
    page.activateWindow();
    return QTest::qWaitForWindowActive(&page) && graph->palette().currentColorGroup() == QPalette::Active;
}

// The first and last logical x where a label draws its text, from a
// render onto a transparent image.
std::pair<int, int> ink(QLabel *label)
{
    const qreal ratio = label->devicePixelRatioF();
    QImage image((QSizeF(label->size()) * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    label->render(&image, {}, {}, QWidget::DrawChildren);
    int left = image.width(), right = -1;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y))) {
                left = std::min(left, x);
                right = std::max(right, x);
            }
        }
    }
    return {int(left / ratio), int(right / ratio)};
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
        NetworkStore store;
        NetworkPage page(store);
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
        NetworkStore store;
        NetworkPage page(store);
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

    void graphFills_data()
    {
        QTest::addColumn<QColor>("accent");
        QTest::newRow("blue") << QColor(0x00, 0x88, 0xff);
        // Grey: Send gets a lightness shift instead of a hue turn.
        QTest::newRow("grey") << QColor(0x80, 0x80, 0x80);
    }

    // Both fills, their overlap, lines drawn over the fills, gaps and a
    // one-point segment, with colours from the Active group even when the
    // palette changes while the window is inactive (#344, #345).
    void graphFills()
    {
        QFETCH(QColor, accent);
        NetworkStore store;
        NetworkPage page(store);
        page.setLocale(QLocale::c());
        page.resize(548, 450);
        page.show();
        page.setInventory(inventory());
        QCoreApplication::processEvents();
        auto *graph = page.findChild<QWidget *>("networkGraph");
        QVERIFY(graph);

        const QColor grid(0x90, 0x90, 0x90);
        QVERIFY(setPaletteWhileInactive(page, accent, grid));

        quint64 received = 0, sent = 0;
        qint64 last = 0;
        const auto sample = [&](qint64 second, double receiveMbps, double sendMbps, bool seed = false) {
            const double elapsed = double(second * 1000 - last) / 1000.;
            last = second * 1000;
            received += quint64(receiveMbps * 1e6 / 8 * elapsed);
            sent += quint64(sendMbps * 1e6 / 8 * elapsed);
            const auto time = std::chrono::milliseconds(Start + second * 1000);
            const std::array<std::optional<NetworkCounters>, 3> readings{NetworkCounters{1, 10, received, sent, time}, {}, {}};
            page.applySample(readings, 2s, seed, false, time.count());
        };
        // Segment A: Receive above Send. A 20 s gap breaks the history.
        sample(0, 0, 0, true);
        for (int second = 2; second <= 40; second += 2)
            sample(second, 4, 1.5);
        // Segment B: Send above Receive, the upload-heavy case.
        sample(60, 0, 0);
        for (int second = 62; second <= 80; second += 2)
            sample(second, 1, 3);
        // A one-point segment at 98 s, then segment C.
        sample(96, 0, 0);
        sample(98, 4, 1.5);
        sample(106, 0, 0);
        for (int second = 108; second <= 118; second += 2)
            sample(second, 4, 1.5);
        QCOMPARE(label(page, "networkGraphScale")->text(), u"5.0 Mbps"_s);

        const auto image = graph->grab().toImage();
        const qreal ratio = image.devicePixelRatio();
        const double right = graph->width() - 1, bottom = graph->height() - 1;
        const auto device = [&](double second, double fraction) {
            return QPoint(qRound((1. - (118. - second) / 120.) * right * ratio), qRound(bottom * fraction * ratio));
        };
        const auto at = [&](double second, double fraction) { return image.pixelColor(device(second, fraction)); };
        // A line pixel drawn over the fills keeps the pen colour exactly.
        // Send is dashed, so look a few columns either side. Compare RGB:
        // secondaryGraphColor() returns an HSL colour, and QColor's == also
        // compares the spec.
        const auto line = [&](double second, double fraction, QColor color, int columns) {
            const auto centre = device(second, fraction);
            for (int dx = -columns; dx <= columns; ++dx) {
                for (int dy = -3; dy <= 3; ++dy) {
                    if (image.pixelColor(centre + QPoint(dx, dy)).rgb() == color.rgb())
                        return true;
                }
            }
            return false;
        };

        const auto send = secondaryGraphColor(accent);
        QVERIFY(send.rgb() != accent.rgb());
        auto receiveFill = accent, sendFill = send;
        receiveFill.setAlpha(40);
        sendFill.setAlpha(40);
        const auto background = at(51, 0.1);
        const auto both = over(over(background, sendFill), receiveFill);
        const auto report = [](QColor got, QColor want) {
            return qPrintable(u"got %1, want %2"_s.arg(got.name(), want.name()));
        };

        // Segment A: Receive 4 of 5 Mbps (y 0.2), Send 1.5 (y 0.7).
        QVERIFY2(line(20, 0.2, accent, 0), "Receive line in the Active accent");
        QCOMPARE(image.pixelColor(image.width() / 2, 0), grid);
        QVERIFY2(line(20, 0.7, send, 8), "Send line over the Receive fill");
        QCOMPARE(at(20, 0.1), background);
        QVERIFY2(near(at(20, 0.4), over(background, receiveFill)), report(at(20, 0.4), over(background, receiveFill)));
        QVERIFY2(near(at(20, 0.85), both), report(at(20, 0.85), both));
        // Segment B: Send 3 Mbps (y 0.4) above Receive 1 (y 0.8).
        QVERIFY2(line(70, 0.4, send, 8), "Send line in the accent's second colour");
        QVERIFY2(line(70, 0.8, accent, 0), "Receive line over the Send fill");
        QVERIFY2(near(at(70, 0.6), over(background, sendFill)), report(at(70, 0.6), over(background, sendFill)));
        QVERIFY2(near(at(70, 0.9), both), report(at(70, 0.9), both));
        // No fill across the gap or around the one-point segment.
        for (const double second : {51., 95., 101.}) {
            QVERIFY2(near(at(second, 0.6), background), report(at(second, 0.6), background));
            QVERIFY2(near(at(second, 0.9), background), report(at(second, 0.9), background));
        }
        QVERIFY2(near(at(113, 0.85), both), report(at(113, 0.85), both));
    }

    void legendMarks_data()
    {
        QTest::addColumn<QColor>("accent");
        QTest::addColumn<Qt::LayoutDirection>("direction");
        QTest::newRow("blue") << QColor(0x00, 0x88, 0xff) << Qt::LeftToRight;
        QTest::newRow("grey") << QColor(0x80, 0x80, 0x80) << Qt::LeftToRight;
        QTest::newRow("right-to-left") << QColor(0x00, 0x88, 0xff) << Qt::RightToLeft;
    }

    // Receive and Send marks: the graph's colours from the Active group,
    // Receive solid and Send dashed on the leading edge, each spanning its
    // caption and value, with Received and Sent still aligned below.
    void legendMarks()
    {
        QFETCH(QColor, accent);
        QFETCH(Qt::LayoutDirection, direction);
        NetworkStore store;
        NetworkPage page(store);
        page.setLayoutDirection(direction);
        page.resize(548, 450);
        page.show();
        page.setInventory(inventory());
        // One seed sample shows Received and Sent, so their alignment is
        // checked on visible, laid-out labels (#346).
        const auto time = std::chrono::milliseconds(Start);
        const std::array<std::optional<NetworkCounters>, 3> readings{NetworkCounters{1, 10, 1000, 1000, time}, {}, {}};
        page.applySample(readings, 2s, true, false, time.count());
        QCoreApplication::processEvents();
        QVERIFY(setPaletteWhileInactive(page, accent, QColor(0x90, 0x90, 0x90)));

        const auto send = secondaryGraphColor(accent);
        const bool rtl = direction == Qt::RightToLeft;
        for (const bool isSend : {false, true}) {
            auto *mark = page.findChild<QWidget *>(isSend ? "networkSendMark" : "networkReceiveMark");
            QVERIFY(mark);
            const auto *caption = label(page, isSend ? "networkSendCaption" : "networkReceiveCaption");
            const auto *value = label(page, isSend ? "networkSend" : "networkReceive");
            const auto *total = label(page, isSend ? "networkSentCaption" : "networkReceivedCaption");
            QVERIFY(mark->isVisible());
            QVERIFY(mark->geometry().top() <= caption->geometry().top());
            QVERIFY(mark->geometry().bottom() >= value->geometry().bottom());
            QVERIFY(rtl ? mark->geometry().left() > caption->geometry().right()
                        : mark->geometry().right() < caption->geometry().left());
            QVERIFY(total->isVisible());
            QVERIFY(total->geometry().top() > value->geometry().bottom());
            QCOMPARE(total->geometry().left(), caption->geometry().left());
            QCOMPARE(total->geometry().right(), caption->geometry().right());

            const auto image = mark->grab().toImage();
            const auto color = isSend ? send : accent;
            const int lineColumn = rtl ? image.width() - 1 : 0;
            int onLine = 0;
            for (int y = 0; y < image.height(); ++y)
                onLine += image.pixelColor(lineColumn, y).rgb() == color.rgb();
            if (isSend)
                QVERIFY2(onLine > image.height() / 3 && onLine < image.height(), "Send mark is dashed");
            else
                QCOMPARE(onLine, image.height());
            auto fill = color;
            fill.setAlpha(40);
            const auto under = page.palette().color(QPalette::Active, QPalette::Window);
            const auto strip = image.pixelColor(rtl ? 0 : image.width() - 1, image.height() / 2);
            QVERIFY2(near(strip, over(under, fill)),
                     qPrintable(u"strip %1, want %2"_s.arg(strip.name(), over(under, fill).name())));
        }
    }

    void tooltipsOnlyOverText_data()
    {
        QTest::addColumn<Qt::LayoutDirection>("direction");
        QTest::newRow("left-to-right") << Qt::LeftToRight;
        QTest::newRow("right-to-left") << Qt::RightToLeft;
    }

    // Labels with a plain toolTip, through the application filter the main
    // window installs (user report, 2026-12-17): the hover area covers the
    // text where QLabel actually draws it (#347: by the text's direction,
    // not the layout's), the empty width beside it shows no tip, and an
    // open tip closes once the pointer moves off the text (#348).
    void tooltipsOnlyOverText()
    {
        QFETCH(Qt::LayoutDirection, direction);
        LabelTextTips filter;
        qApp->installEventFilter(&filter);
        NetworkStore store;
        NetworkPage page(store);
        page.setLocale(QLocale::c());
        page.setLayoutDirection(direction);
        page.resize(900, 450);
        page.show();
        page.setInventory(inventory());
        page.selectAdapter(3);
        WifiDetails details;
        details.generation = WifiGeneration::Wifi6;
        details.band = WifiBand::GHz5;
        details.widthMHz = 80;
        details.receiveKbps = 1200000;
        details.transmitKbps = 433000;
        page.applyWifi(3, details, u"Example"_s);
        QCoreApplication::processEvents();
        auto *link = label(page, "networkLink");
        QVERIFY(link->isVisible());
        QVERIFY(link->toolTip().contains(u"Transmit"));

        // Latin text draws on the left even in a right-to-left layout.
        const auto [inkLeft, inkRight] = ink(link);
        QVERIFY(inkRight > inkLeft);
        QVERIFY(link->width() > inkRight - inkLeft + 40);
        QCOMPARE(inkLeft < link->width() / 2, true);
        const auto area = labelTextArea(link);
        QVERIFY2(area.left() <= inkLeft && area.right() >= inkRight,
                 qPrintable(u"area %1..%2, ink %3..%4"_s.arg(area.left()).arg(area.right()).arg(inkLeft).arg(inkRight)));
        const QPoint text((inkLeft + inkRight) / 2, link->height() / 2);
        // The middle of the empty width, well inside the label at any scale.
        const QPoint gap((area.right() + link->width()) / 2, link->height() / 2);
        QVERIFY(!area.contains(gap));

        const auto hover = [link](QPoint pos) {
            QHelpEvent help(QEvent::ToolTip, pos, link->mapToGlobal(pos));
            QApplication::sendEvent(link, &help);
        };
        QToolTip::hideText();
        QTRY_VERIFY(!QToolTip::isVisible());
        hover(gap);
        QVERIFY(!QToolTip::isVisible());
        hover(text);
        QTRY_VERIFY(QToolTip::isVisible());
        QVERIFY(QToolTip::text().contains(u"Transmit"));
        // Moving off the text closes the tip without waiting for a rest.
        // The offscreen screen is 800 device pixels wide and the left-to-
        // right gap lies past it, where no mouse events arrive, so the
        // right-to-left row (label on the left) checks this at both scales.
        const auto screen = link->screen()->geometry();
        if (screen.contains(link->mapToGlobal(text)) && screen.contains(link->mapToGlobal(gap))) {
            QTest::mouseMove(link, text);
            QTest::mouseMove(link, gap);
            QTest::qWait(400);
            QVERIFY(!QToolTip::isVisible());
        } else {
            QVERIFY(QGuiApplication::platformName() == u"offscreen"_s);
        }

        // Right-to-left text (an Arabic network name, say) draws on the
        // right in either layout.
        QLabel arabic(u"شبكة المنزل"_s);
        arabic.setLayoutDirection(direction);
        arabic.setToolTip(u"tip"_s);
        arabic.resize(400, 20);
        arabic.show();
        const auto [arabicLeft, arabicRight] = ink(&arabic);
        QVERIFY(arabicLeft > arabic.width() / 2);
        const auto arabicArea = labelTextArea(&arabic);
        QVERIFY2(arabicArea.left() <= arabicLeft && arabicArea.right() >= arabicRight,
                 qPrintable(u"area %1..%2, ink %3..%4"_s.arg(arabicArea.left()).arg(arabicArea.right())
                                .arg(arabicLeft).arg(arabicRight)));
        QVERIFY(!arabicArea.contains(QPoint(2, 10)));

        // Rich text keeps the whole label.
        QLabel rich(u"<b>bold</b>"_s);
        rich.resize(300, 20);
        QCOMPARE(labelTextArea(&rich), rich.rect());
    }

    // The Wi-Fi signal bars' dBm tip shows only over the bars.
    void signalTooltipOnlyOverBars()
    {
        NetworkStore store;
        NetworkPage page(store);
        page.resize(900, 450);
        page.show();
        page.setInventory(inventory());
        page.selectAdapter(3);
        WifiDetails details;
        details.signalBars = 3;
        details.signalDbm = -59;
        page.applyWifi(3, details, u"Example"_s);
        QCoreApplication::processEvents();
        auto *bars = page.findChild<QWidget *>("networkSignal");
        QVERIFY(bars && bars->isVisible() && bars->width() > 100);
        const auto hover = [bars](QPoint pos) {
            QHelpEvent help(QEvent::ToolTip, pos, bars->mapToGlobal(pos));
            QApplication::sendEvent(bars, &help);
        };
        QToolTip::hideText();
        QTRY_VERIFY(!QToolTip::isVisible());
        hover({bars->width() - 2, bars->height() / 2});
        QVERIFY(!QToolTip::isVisible());
        hover({10, bars->height() / 2});
        QTRY_VERIFY(QToolTip::isVisible());
        QCOMPARE(QToolTip::text(), u"-59 dBm"_s);
        QToolTip::hideText();
    }

    void ratesAndScale()
    {
        NetworkStore store;
        NetworkPage page(store);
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

    void totalsBetweenPoints()
    {
        NetworkSeries series;
        auto read = [&](std::chrono::milliseconds t, quint64 bytes, bool seed = false) {
            series.sample(NetworkCounters{1, 10, bytes, 0, t}, 2s, seed, false);
        };
        read(0s, 0, true);
        read(2s, 200);
        read(3s, 390, true);
        QCOMPARE(series.history.size(), 1);
        QCOMPARE(series.counters->receiveBytes, 390u);
        read(4s, 400);
        QCOMPARE(series.rates->receiveBps, 800.);
        read(7800ms, 780);
        QVERIFY(series.rates && !series.history.last().breakBefore);
        series.noteInterval(5000);
        series.noteInterval(2000);
        read(13s, 1300);
        QVERIFY(series.rates && !series.history.last().breakBefore);
        read(14s, 1600, true);
        read(15s, 1500, true); // Still above the baseline but below the latest total.
        QVERIFY(!series.rates);
        read(17s, 1700);
        QVERIFY(series.history.last().breakBefore);
        QCOMPARE(series.rates->receiveBps, 800.);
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
        counters.sampledAt += interruption == 1 ? 0ms : interruption == 2 ? -1ms : interruption == 6 ? 4501ms : 2s;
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

        counters.sampledAt += 4500ms; // The exact 2.25× boundary still produces a point.
        counters.receiveBytes += 4500;
        counters.transmitBytes += 2250;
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
        NetworkStore store;
        NetworkPage page(store);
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
