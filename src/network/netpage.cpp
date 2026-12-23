// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "netpage.h"
#include "ui/linegraph_p.h"
#include "ui/memorysize_p.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
QString kindText(NetworkKind kind)
{
    return kind == NetworkKind::Ethernet ? NetworkPage::tr("Ethernet") : NetworkPage::tr("Wi-Fi");
}

enum class RateUnit { Kbps, Mbps, Gbps };

RateUnit rateUnit(double bps)
{
    if (bps >= 1e9)
        return RateUnit::Gbps;
    return bps >= 1e6 ? RateUnit::Mbps : RateUnit::Kbps;
}

QString rateNumber(double bps, RateUnit unit, const QLocale &locale)
{
    const double divisor = unit == RateUnit::Gbps ? 1e9 : unit == RateUnit::Mbps ? 1e6 : 1e3;
    const double value = bps / divisor;
    return value < 1 ? locale.toString(0) : locale.toString(value, 'f', value < 10 ? 1 : 0);
}

QString rateWithUnit(const QString &number, RateUnit unit)
{
    switch (unit) {
    case RateUnit::Kbps: return NetworkPage::tr("%1 Kbps").arg(number);
    case RateUnit::Mbps: return NetworkPage::tr("%1 Mbps").arg(number);
    case RateUnit::Gbps: return NetworkPage::tr("%1 Gbps").arg(number);
    }
    Q_UNREACHABLE();
}

QString rateText(double bps, const QLocale &locale)
{
    const auto unit = rateUnit(bps);
    return rateWithUnit(rateNumber(bps, unit, locale), unit);
}

QString wifiGeneration(std::optional<WifiGeneration> generation)
{
    if (!generation)
        return {};
    switch (*generation) {
    case WifiGeneration::Wifi4: return NetworkPage::tr("Wi-Fi 4");
    case WifiGeneration::Wifi5: return NetworkPage::tr("Wi-Fi 5");
    case WifiGeneration::Wifi6: return NetworkPage::tr("Wi-Fi 6");
    case WifiGeneration::Wifi6E: return NetworkPage::tr("Wi-Fi 6E");
    case WifiGeneration::Wifi7: return NetworkPage::tr("Wi-Fi 7");
    }
    Q_UNREACHABLE();
}

QString wifiBand(WifiBand band, const QLocale &locale)
{
    switch (band) {
    case WifiBand::GHz24: return NetworkPage::tr("%1 GHz").arg(locale.toString(2.4, 'f', 1));
    case WifiBand::GHz5: return NetworkPage::tr("%1 GHz").arg(locale.toString(5));
    case WifiBand::GHz6: return NetworkPage::tr("%1 GHz").arg(locale.toString(6));
    case WifiBand::GHz60: return NetworkPage::tr("%1 GHz").arg(locale.toString(60));
    }
    Q_UNREACHABLE();
}

double graphCeiling(double peak)
{
    for (double decade = 100000.; ; decade *= 10.) {
        for (const double step : {1., 2., 5.}) {
            if (peak < step * decade)
                return step * decade;
        }
    }
}

}

class NetworkPage::SignalBars final : public QWidget
{
public:
    SignalBars()
    {
        setObjectName(u"networkSignal"_s);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }

    QSize sizeHint() const override { return {34, fontMetrics().height()}; }

    void sync(int bars, const QString &dbm)
    {
        if (m_bars != bars) {
            m_bars = bars;
            update();
        }
        const auto description = NetworkPage::tr("%1 of 4 bars").arg(locale().toString(bars));
        setAccessibleName(description);
        setAccessibleDescription(dbm);
        setToolTip(dbm);
    }

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip) {
            // Only over the bars, not the empty width the grid gives this
            // widget (Gemini's note on #348); Qt closes the tip once the
            // pointer leaves them.
            const auto *help = static_cast<const QHelpEvent *>(event);
            const auto bars = QStyle::visualRect(layoutDirection(), rect(), {0, 0, BarsWidth, height()})
                                  .adjusted(-3, 0, 3, 0) & rect();
            if (!toolTip().isEmpty() && bars.contains(help->pos()))
                QToolTip::showText(help->globalPos(), toolTip(), this, bars, toolTipDuration());
            else
                QToolTip::hideText();
            return true;
        }
        return QWidget::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        for (int i = 0; i < 4; ++i) {
            const int h = (i + 1) * 3;
            painter.fillRect(QStyle::visualRect(layoutDirection(), rect(), {i * 7, (height() + 12) / 2 - h, 5, h}),
                             palette().color(i < m_bars ? QPalette::Text : QPalette::Mid));
        }
    }

private:
    static constexpr int BarsWidth = 3 * 7 + 5; // Four 5 px bars, 7 px apart.
    int m_bars = 0;
};

struct NetworkPage::Throughput {
    using Point = NetworkPoint;
    static constexpr int Lines = 2; // Receive and Send.
    static constexpr double MinimumScale = 100000.;
    static double value(const Point &point, int line) { return line ? point.rates.sendBps : point.rates.receiveBps; }
    static double ceiling(double peak) { return graphCeiling(peak); }
    static QString scale(double ceiling, const QLocale &locale) { return rateText(ceiling, locale); }
    static QString tip(const QString &age, const Point &point, const QLocale &locale)
    {
        return NetworkPage::tr("%1 s ago\nReceive: %2\nSend: %3")
            .arg(age, rateText(point.rates.receiveBps, locale), rateText(point.rates.sendBps, locale));
    }
};

NetworkPage::NetworkPage(NetworkStore &store, QWidget *parent) : QWidget(parent), m_store(store)
{
    setObjectName(u"networkPage"_s);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_empty = new QLabel;
    m_empty->setObjectName(u"networkEmpty"_s);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    layout->addWidget(m_empty, 1);

    m_contents = new QWidget;
    auto *contents = new QVBoxLayout(m_contents);
    contents->setContentsMargins(0, 0, 0, 0);
    contents->setSpacing(4);
    layout->addWidget(m_contents, 1);

    m_switcher = new QComboBox;
    m_switcher->setObjectName(u"networkAdapter"_s);
    m_switcher->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_switcher->setMinimumContentsLength(14);
    m_switcher->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    contents->addWidget(m_switcher);
    connect(m_switcher, &QComboBox::currentIndexChanged, this, [this] {
        selectAdapter(m_switcher->currentData().toInt());
    });

    auto *heading = new QHBoxLayout;
    m_title = new QLabel;
    heading->addWidget(m_title);
    m_model = new DetailLabel(Qt::AlignTrailing | Qt::AlignVCenter);
    m_model->setObjectName(u"networkModel"_s);
    heading->addWidget(m_model, 1);
    contents->addLayout(heading);

    auto *plot = new QVBoxLayout;
    plot->setSpacing(0);
    m_scale = new QLabel;
    m_scale->setObjectName(u"networkGraphScale"_s);
    m_scale->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter);
    plot->addWidget(m_scale);
    m_graph = new LineGraph<Throughput>(m_scale, u"networkGraph"_s);
    plot->addWidget(m_graph, 1);
    m_caption = new QLabel;
    plot->addWidget(m_caption);
    contents->addLayout(plot, 1);

    auto *columns = new QHBoxLayout;
    columns->setSpacing(12);
    auto *left = new QGridLayout;
    auto *right = new QGridLayout;
    for (auto *grid : {left, right}) {
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(2);
        grid->setAlignment(Qt::AlignTop);
        columns->addLayout(grid, 1);
    }
    // Columns 0 and 2 hold the Receive and Send legend marks, so Received
    // and Sent stay aligned under Receive and Send.
    left->setColumnStretch(1, 1);
    left->setColumnStretch(3, 1);
    for (const bool send : {false, true})
        left->addWidget(new LegendMark(send, send ? u"networkSendMark"_s : u"networkReceiveMark"_s), 0, 2 * int(send), 2, 1);
    right->setColumnStretch(0, 2);
    right->setColumnStretch(1, 3);

    constexpr std::array<const char *, Count> names{
        "networkReceive", "networkSend", "networkReceived", "networkSent", "networkLink", "networkConnection",
        "networkIPv4", "networkIPv6", "networkName", "networkSignalText", "networkBand"
    };
    m_signal = new SignalBars;
    for (int i = 0; i < Count; ++i) {
        auto *caption = m_captions[i] = new DetailLabel;
        const auto name = QLatin1StringView(names[i]);
        caption->setObjectName(name + u"Caption"_s);
        if (i == Signal) {
            m_values[i] = nullptr;
            right->addWidget(caption, i - Link, 0);
            right->addWidget(m_signal, i - Link, 1);
            continue;
        }
        auto *value = m_values[i] = new DetailLabel;
        value->setObjectName(name);
        if (i < Link) {
            left->addWidget(caption, 2 * (i / 2), 1 + 2 * (i % 2));
            left->addWidget(value, 2 * (i / 2) + 1, 1 + 2 * (i % 2));
        } else {
            right->addWidget(caption, i - Link, 0);
            right->addWidget(value, i - Link, 1);
        }
    }
    contents->addLayout(columns);
    updateFonts();
    retranslate();
}

void NetworkPage::showStore()
{
    m_attached = true;
    rebuildSwitcher();
    showAdapter();
}

void NetworkPage::detachHistory()
{
    m_attached = false;
    // Off-page inventory changes can erase the selected ring.
    m_graph->sync(nullptr, m_store.m_end);
}

void NetworkPage::setInventory(const NetworkInventory &inventory)
{
    if (selectedIfindex() != selectNetworkAdapter(inventory, selectedIfindex()))
        m_graph->sync(nullptr, m_store.m_end);
    m_store.setInventory(inventory);
    rebuildSwitcher();
    showAdapter();
}

void NetworkPage::selectAdapter(int ifindex)
{
    if (!m_store.selectAdapter(ifindex))
        return;
    {
        const QSignalBlocker blocker(m_switcher);
        m_switcher->setCurrentIndex(m_switcher->findData(ifindex));
    }
    showAdapter();
}

void NetworkPage::stop(qint64 end)
{
    m_store.stop(end);
    showRates(series(selectedIfindex()));
    showHistory();
}

void NetworkPage::applySample(std::span<const std::optional<NetworkCounters>> readings, std::chrono::milliseconds cadence,
                              bool seed, bool suspended, qint64 end)
{
    m_store.applySample(readings, cadence, seed, suspended, end);
    showRates(series(selectedIfindex()));
    showHistory();
}

void NetworkPage::applyWifi(int ifindex, const std::optional<WifiDetails> &details, QStringView name)
{
    if (m_store.applyWifi(ifindex, details, name) && ifindex == selectedIfindex())
        showWifi(m_store.m_adapters.at(ifindex));
}

void NetworkPage::rebuildSwitcher()
{
    const QSignalBlocker blocker(m_switcher);
    m_switcher->clear();
    for (const auto &adapter : inventory().adapters) {
        auto label = kindText(adapter.kind);
        if (adapter.labelNumber)
            label = tr("%1 %2").arg(label, locale().toString(adapter.labelNumber));
        if (!adapter.connected)
            label = tr("%1 (%2)").arg(label, tr("Not connected"));
        m_switcher->addItem(label, adapter.ifindex);
        m_switcher->setItemData(m_switcher->count() - 1, label, Qt::ToolTipRole);
    }
    m_switcher->setCurrentIndex(m_switcher->findData(selectedIfindex()));
}

void NetworkPage::showAdapter()
{
    const auto adapter = std::ranges::find(inventory().adapters, selectedIfindex(), &NetworkAdapter::ifindex);
    const bool hasAdapter = adapter != inventory().adapters.end();
    m_contents->setVisible(hasAdapter);
    m_empty->setVisible(!hasAdapter);
    if (!hasAdapter) {
        m_graph->sync(nullptr, m_store.m_end);
        return;
    }

    m_title->setText(kindText(adapter->kind));
    m_model->sync(adapter->model, adapter->fullModel);
    for (const auto field : {IPv4, IPv6}) {
        QStringList addresses;
        for (const auto &address : adapter->addresses) {
            if ((field == IPv4) == (address.kind == NetworkAddressKind::IPv4))
                addresses.append(address.text);
        }
        setRow(field, addresses.value(0), addresses.join(u'\n'));
    }

    const bool wifi = adapter->kind == NetworkKind::Wifi;
    m_captions[Link]->sync(wifi ? tr("Link rate") : tr("Link speed"));
    const auto &view = m_store.m_adapters.at(selectedIfindex());
    if (wifi) {
        showWifi(view);
    } else {
        const auto speed = adapter->speedMbps;
        setRow(Link, adapter->connected && speed ? rateText(*speed * 1e6, locale()) : QString());
        setRow(Connection, kindText(adapter->kind));
        for (const auto field : {Name, Signal, Band})
            setRow(field, {});
    }
    showRates(&view.series);
    showHistory();
}

void NetworkPage::showHistoryThrough(qint64 end)
{
    m_store.m_end = end;
    showHistory();
}

void NetworkPage::showHistory()
{
    if (!m_attached)
        return;
    const auto *view = series(selectedIfindex());
    m_graph->sync(view ? &view->history : nullptr, m_store.m_end);
}

void NetworkPage::showRates(const NetworkSeries *series)
{
    if (!series)
        return;
    const auto loc = locale();
    const auto &rates = series->rates;
    const auto &counters = series->counters;
    setRow(Receive, rates ? rateText(rates->receiveBps, loc) : u"—"_s);
    setRow(Send, rates ? rateText(rates->sendBps, loc) : u"—"_s);
    const auto tip = counters ? tr("Since the adapter was set up (at boot, when it was plugged in, or when its driver loaded).") : QString();
    setRow(Received, counters ? readableSize(ByteSize{counters->receiveBytes}, loc) : QString(), tip);
    setRow(Sent, counters ? readableSize(ByteSize{counters->transmitBytes}, loc) : QString(), tip);
}

void NetworkPage::showWifi(const AdapterView &adapter)
{
    const auto &wifi = adapter.wifi;
    const auto loc = locale();
    const auto rx = wifi ? wifi->receiveKbps : std::nullopt;
    const auto tx = wifi ? wifi->transmitKbps : std::nullopt;
    QString rate, tip;
    if (rx && tx) {
        const auto rxUnit = rateUnit(*rx * 1e3), txUnit = rateUnit(*tx * 1e3);
        rate = rxUnit == txUnit
            ? rateWithUnit(tr("%1 / %2").arg(rateNumber(*rx * 1e3, rxUnit, loc), rateNumber(*tx * 1e3, txUnit, loc)), rxUnit)
            : tr("%1 / %2").arg(rateText(*rx * 1e3, loc), rateText(*tx * 1e3, loc));
        tip = tr("Receive: %1\nTransmit: %2").arg(rateText(*rx * 1e3, loc), rateText(*tx * 1e3, loc));
    } else if (rx || tx) {
        rate = rateText(rx ? *rx * 1e3 : *tx * 1e3, loc);
        tip = rx ? tr("Receive: %1").arg(rate) : tr("Transmit: %1").arg(rate);
    }
    setRow(Link, rate, tip);
    setRow(Connection, wifi ? wifiGeneration(wifi->generation) : QString());
    setRow(Name, wifi ? adapter.networkName.isEmpty() ? tr("Hidden network") : adapter.networkName : QString());
    if (wifi && wifi->signalBars && wifi->signalDbm) {
        const auto dbm = tr("%1 dBm").arg(loc.toString(*wifi->signalDbm));
        m_signal->sync(wifi->signalBars, dbm);
        setRow(Signal, dbm);
    } else {
        setRow(Signal, {});
    }
    setRow(Band, wifi && wifi->band ? wifiBand(*wifi->band, loc) : QString(),
           wifi && wifi->widthMHz ? tr("Channel width: %1 MHz").arg(loc.toString(*wifi->widthMHz)) : QString());
}

void NetworkPage::setRow(Field field, const QString &value, const QString &tip)
{
    QWidget *widget = field == Signal ? static_cast<QWidget *>(m_signal) : m_values[field];
    if (widget->isHidden() != value.isEmpty()) {
        widget->setVisible(!value.isEmpty());
        m_captions[field]->setVisible(!value.isEmpty());
    }
    if (field != Signal)
        m_values[field]->sync(value, tip);
}

void NetworkPage::retranslate()
{
    m_empty->setText(tr("No network adapters"));
    m_switcher->setAccessibleName(tr("Network adapter"));
    m_caption->setText(tr("Throughput over 2 minutes"));
    m_graph->setAccessibleName(tr("Receive and send throughput over 2 minutes"));
    m_scale->setAccessibleName(tr("Throughput scale"));
    const std::array<QString, Count> captions{tr("Receive"), tr("Send"), tr("Received"), tr("Sent"), tr("Link speed"),
        tr("Connection type"), tr("IPv4 address"), tr("IPv6 address"), tr("Network name"), tr("Signal strength"), tr("Band")};
    for (int i = 0; i < Count; ++i)
        m_captions[i]->sync(captions[i]);
    rebuildSwitcher();
    showAdapter();
    m_graph->refreshText();
}

void NetworkPage::updateFonts()
{
    m_graph->setMinimumHeight(6 * fontMetrics().lineSpacing());
    auto large = font();
    if (large.pointSizeF() > 0)
        large.setPointSizeF(large.pointSizeF() + 2);
    else
        large.setPixelSize(large.pixelSize() + 3);
    for (int i = 0; i < Link; ++i)
        m_values[i]->setFont(large);
    m_signal->updateGeometry();
}

void NetworkPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    switch (event->type()) {
    case QEvent::LanguageChange:
    case QEvent::LocaleChange:
        retranslate();
        break;
    case QEvent::FontChange:
    case QEvent::ApplicationFontChange:
    case QEvent::StyleChange:
        updateFonts();
        break;
    default:
        break;
    }
}
}
