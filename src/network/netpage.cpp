// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "netpage.h"
#include "ui/graphcolors_p.h"
#include "ui/graphhover_p.h"
#include "ui/memorysize_p.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <tuple>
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

QString plainTooltip(const QString &text)
{
    if (text.isEmpty())
        return {};
    return u"<qt>"_s + text.toHtmlEscaped().replace(u'\n', u"<br>"_s) + u"</qt>"_s;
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

// Receive is the accent, Send the accent's second colour; Send's dash
// still tells them apart where the two colours come out close. Read from
// the Active group because callers cache them: a palette change can
// arrive while the window is inactive, and no PaletteChange follows when
// it is activated again (#344, the CPU page's #60).
struct SeriesColors {
    QColor receive, send;
};

SeriesColors seriesColors(const QPalette &palette)
{
    const auto accent = palette.color(QPalette::Active, QPalette::Highlight);
    return {accent, secondaryGraphColor(accent)};
}

// Light enough that where both graph fills overlap, both still show.
constexpr int FillAlpha = 40;

// Made once per palette change, so painting copies it without allocating.
QBrush translucent(QColor color)
{
    color.setAlpha(FillAlpha);
    return QBrush(color);
}

// A sample of one graph series beside its readout, spanning the caption
// and the value: the series' line on the leading edge (Send dashed, so the
// two differ without colour) with a strip of its fill.
class LegendMark final : public QWidget
{
public:
    explicit LegendMark(bool send) : m_send(send)
    {
        setObjectName(send ? u"networkSendMark"_s : u"networkReceiveMark"_s);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        updateStyle();
    }

    QSize sizeHint() const override { return {Width, 0}; }
    QSize minimumSizeHint() const override { return {Width, 0}; }

protected:
    void changeEvent(QEvent *event) override
    {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
            updateStyle();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        const bool rtl = layoutDirection() == Qt::RightToLeft;
        painter.fillRect(QRectF(rtl ? 0 : LineWidth, 0, Width - LineWidth, height()), m_fill);
        painter.setPen(m_pen);
        const qreal x = rtl ? Width - LineWidth / 2. : LineWidth / 2.;
        painter.drawLine(QPointF(x, 0), QPointF(x, height()));
    }

private:
    static constexpr int Width = 6, LineWidth = 2;

    void updateStyle()
    {
        const auto colors = seriesColors(palette());
        const auto color = m_send ? colors.send : colors.receive;
        m_pen = QPen(color, LineWidth, m_send ? Qt::DashLine : Qt::SolidLine, Qt::FlatCap);
        m_fill = translucent(color);
        update();
    }

    bool m_send;
    QPen m_pen;
    QBrush m_fill;
};
}

void NetworkSeries::stop()
{
    counters.reset();
    rates.reset();
    breakHistory();
}

void NetworkSeries::sample(const std::optional<NetworkCounters> &reading, std::chrono::milliseconds cadence,
                           bool seed, bool suspended)
{
    const auto previous = std::exchange(counters, reading);
    rates.reset();
    if (!reading || suspended) {
        m_breakPending = true;
        return;
    }
    if (!previous || seed)
        return;
    const auto elapsed = reading->sampledAt - previous->sampledAt;
    if (elapsed <= std::chrono::nanoseconds::zero() || elapsed > 3 * cadence / 2
        || networkCounterChange(*previous, *reading) != NetworkCounterChange::Continuous) {
        m_breakPending = true;
        return;
    }
    const auto seconds = std::chrono::duration<double>(elapsed).count();
    rates = NetworkRates{double(reading->receiveBytes - previous->receiveBytes) * 8 / seconds,
                         double(reading->transmitBytes - previous->transmitBytes) * 8 / seconds};
    history.append({std::chrono::duration_cast<std::chrono::milliseconds>(reading->sampledAt).count(),
                    *rates, std::exchange(m_breakPending, false), int(cadence.count())});
}

int selectNetworkAdapter(const NetworkInventory &inventory, int selectedIfindex)
{
    if (std::ranges::find(inventory.adapters, selectedIfindex, &NetworkAdapter::ifindex) != inventory.adapters.end())
        return selectedIfindex;
    if (inventory.defaultIfindex)
        return *inventory.defaultIfindex;
    const auto connected = std::ranges::find(inventory.adapters, true, &NetworkAdapter::connected);
    if (connected != inventory.adapters.end())
        return connected->ifindex;
    return inventory.adapters.isEmpty() ? 0 : inventory.adapters.front().ifindex;
}

class NetworkPage::DetailLabel final : public QLabel
{
public:
    explicit DetailLabel(Qt::Alignment align = Qt::AlignLeading | Qt::AlignVCenter)
    {
        setAlignment(align);
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void sync(const QString &value, const QString &tip = {})
    {
        if (m_full == value && m_tip == tip)
            return;
        if (m_full != value) {
            m_full = value;
            m_fullWidth = -1;
        }
        m_tip = tip;
        setAccessibleName(value);
        fit();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        fit();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
            m_fullWidth = -1;
            fit();
        }
    }

private:
    void fit()
    {
        const QFontMetrics metrics(font());
        if (m_fullWidth < 0)
            m_fullWidth = metrics.horizontalAdvance(m_full);
        const int width = contentsRect().width();
        const auto visible = width < m_fullWidth ? metrics.elidedText(m_full, Qt::ElideRight, width) : m_full;
        if (text() != visible)
            setText(visible);
        const auto tooltip = !m_tip.isEmpty() ? m_tip : visible == m_full ? QString() : m_full;
        if (m_tooltip != tooltip) {
            m_tooltip = tooltip;
            setToolTip(plainTooltip(tooltip));
        }
    }

    QString m_full, m_tip, m_tooltip;
    int m_fullWidth = -1;
};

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

class NetworkPage::Graph final : public QWidget
{
public:
    explicit Graph(QLabel *scale) : m_scale(scale)
    {
        setObjectName(u"networkGraph"_s);
        // Two spare points close a segment down to the bottom for its fill.
        m_receive.reserve(NetworkHistory::Capacity + 2);
        m_send.reserve(NetworkHistory::Capacity + 2);
        updatePens();
    }

    void sync(const NetworkHistory *history, qint64 end)
    {
        m_history = history;
        m_end = end;
        m_first = 0;
        m_count = 0;
        double peak = 0.;
        if (history) {
            while (m_first < history->size() && (*history)[m_first].timeMs <= end - NetworkHistory::SpanMs)
                ++m_first;
            for (int i = m_first; i < history->size() && (*history)[i].timeMs <= end; ++i) {
                const auto &rates = (*history)[i].rates;
                peak = std::max({peak, rates.receiveBps, rates.sendBps});
                ++m_count;
            }
        }
        const auto ceiling = graphCeiling(peak);
        if (m_ceiling != ceiling) {
            m_ceiling = ceiling;
            refreshScale();
        }
        m_hover.refresh(this);
        if (isVisible())
            update();
    }

    void refreshText()
    {
        refreshScale();
        m_hover.refresh(this);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const int right = width() - 1, bottom = height() - 1;
        QPainter painter(this);
        // Fill inside the widget so the top stroke survives fractional scale.
        const qreal border = 1 / devicePixelRatioF();
        painter.fillRect(QRectF(0, 0, width(), border), m_grid);
        painter.fillRect(QRectF(0, height() - border, width(), border), m_grid);
        painter.fillRect(QRectF(0, 0, border, height()), m_grid);
        painter.fillRect(QRectF(width() - border, 0, border, height()), m_grid);
        painter.setPen(m_grid);
        for (int quarter : {1, 2, 3}) {
            const int y = qRound(bottom * (quarter / 4.));
            painter.drawLine(0, y, right, y);
        }
        const auto fill = [&](QPolygonF &line, const QBrush &brush) {
            if (line.size() < 2)
                return;
            line << QPointF(line.last().x(), bottom) << QPointF(line.first().x(), bottom);
            painter.setBrush(brush);
            painter.drawPolygon(line);
            line.resize(line.size() - 2);
        };
        const auto draw = [&](const QPolygonF &line, const QPen &pen) {
            painter.setPen(pen);
            if (line.size() == 1)
                painter.drawPoint(line.first());
            else if (!line.isEmpty())
                painter.drawPolyline(line);
        };
        // Both fills go under both lines, so neither direction hides the
        // other's line whichever one carries more traffic.
        const auto flush = [&] {
            painter.setPen(Qt::NoPen);
            fill(m_send, m_sendFill);
            fill(m_receive, m_receiveFill);
            painter.setBrush(Qt::NoBrush);
            draw(m_send, m_sendPen);
            draw(m_receive, m_receivePen);
            m_receive.clear();
            m_send.clear();
        };
        m_receive.clear();
        m_send.clear();
        for (int i = m_first; i < m_first + m_count; ++i) {
            const auto &point = (*m_history)[i];
            if (point.breakBefore)
                flush();
            const double x = (1. - double(m_end - point.timeMs) / NetworkHistory::SpanMs) * right;
            m_receive.append(QPointF(x, bottom * (1. - point.rates.receiveBps / m_ceiling)));
            m_send.append(QPointF(x, bottom * (1. - point.rates.sendBps / m_ceiling)));
        }
        flush();
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::PaletteChange)
            updatePens();
        if (m_hover.handle(this, event, [this](QPoint pos) { return tooltip(pos); }))
            return true;
        return QWidget::event(event);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        m_hover.refresh(this);
    }

private:
    void refreshScale()
    {
        const auto text = rateText(m_ceiling, locale());
        if (m_scale->text() != text)
            m_scale->setText(text);
    }

    QString tooltip(QPoint pos) const
    {
        if (!m_count || width() < 2 || pos.x() < 0 || pos.x() >= width())
            return {};
        constexpr auto span = NetworkHistory::SpanMs;
        const auto time = m_end - span + qRound64(double(pos.x()) * span / (width() - 1));
        const auto *point = nearestHistoryPoint<NetworkPoint>(m_count,
            [this](qsizetype i) -> const NetworkPoint & { return (*m_history)[m_first + i]; },
            [](const NetworkPoint &) { return true; }, m_end, time, span);
        if (!point)
            return {};
        const auto loc = locale();
        return plainTooltip(NetworkPage::tr("%1 s ago\nReceive: %2\nSend: %3")
            .arg(historyPointAge(m_end, *point, loc), rateText(point->rates.receiveBps, loc),
                 rateText(point->rates.sendBps, loc)));
    }

    void updatePens()
    {
        // Cached, so read the Active group (#344; see seriesColors()).
        m_grid = palette().color(QPalette::Active, QPalette::Mid);
        const auto colors = seriesColors(palette());
        m_receivePen = QPen(colors.receive);
        m_sendPen = QPen(colors.send, 1, Qt::DashLine);
        m_receiveFill = translucent(colors.receive);
        m_sendFill = translucent(colors.send);
        update();
    }

    QLabel *m_scale;
    const NetworkHistory *m_history = nullptr;
    qint64 m_end = 0;
    int m_first = 0, m_count = 0;
    double m_ceiling = 100000.;
    QPolygonF m_receive, m_send;
    QColor m_grid;
    QBrush m_receiveFill, m_sendFill;
    QPen m_receivePen, m_sendPen;
    Hover m_hover;
};

NetworkPage::NetworkPage(QWidget *parent) : QWidget(parent)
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
    m_graph = new Graph(m_scale);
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
        left->addWidget(new LegendMark(send), 0, 2 * int(send), 2, 1);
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

void NetworkPage::setInventory(const NetworkInventory &inventory)
{
    const auto selected = selectNetworkAdapter(inventory, m_selected);
    if (m_selected != selected)
        m_graph->sync(nullptr, m_end);
    for (const auto &old : m_inventory.adapters) {
        const auto current = std::ranges::find(inventory.adapters, old.ifindex, &NetworkAdapter::ifindex);
        if (current == inventory.adapters.end()) {
            m_adapters.erase(old.ifindex);
        } else if (current->registration != old.registration) {
            // Preserve a break marker even if the same ifindex is reused.
            auto &view = m_adapters.at(old.ifindex);
            view = {};
            view.series.stop();
        } else if (!current->connected || current->adminDown || current->runtimeSuspended) {
            auto &view = m_adapters.at(old.ifindex);
            view.series.stop();
            view.wifi.reset();
            view.networkName.clear();
        }
    }
    for (const auto &adapter : inventory.adapters)
        m_adapters.try_emplace(adapter.ifindex);
    m_inventory = inventory;
    m_selected = selected;
    rebuildSwitcher();
    showAdapter();
}

void NetworkPage::selectAdapter(int ifindex)
{
    if (ifindex == m_selected || !m_adapters.contains(ifindex))
        return;
    m_selected = ifindex;
    {
        const QSignalBlocker blocker(m_switcher);
        m_switcher->setCurrentIndex(m_switcher->findData(ifindex));
    }
    showAdapter();
}

void NetworkPage::stop(qint64 end)
{
    m_end = end;
    for (auto &[index, view] : m_adapters)
        view.series.stop();
    showRates(series(m_selected));
    showHistory();
}

void NetworkPage::breakHistory()
{
    for (auto &[index, view] : m_adapters)
        view.series.breakHistory();
}

void NetworkPage::applySample(std::span<const std::optional<NetworkCounters>> readings, std::chrono::milliseconds cadence,
                              bool seed, bool suspended, qint64 end)
{
    Q_ASSERT(readings.size() == size_t(m_inventory.adapters.size()));
    m_end = end;
    for (size_t i = 0; i < readings.size(); ++i) {
        auto &series = m_adapters.at(m_inventory.adapters[qsizetype(i)].ifindex).series;
        series.sample(readings[i], cadence, seed, suspended);
        if (readings[i])
            m_end = std::max<qint64>(m_end, std::chrono::duration_cast<std::chrono::milliseconds>(readings[i]->sampledAt).count());
    }
    showRates(series(m_selected));
    showHistory();
}

void NetworkPage::applyWifi(int ifindex, const std::optional<WifiDetails> &details, QStringView name)
{
    const auto found = m_adapters.find(ifindex);
    if (found == m_adapters.end())
        return;
    auto &view = found->second;
    const auto fields = [](const WifiDetails &w) {
        return std::tie(w.signalDbm, w.widthMHz, w.signalBars, w.receiveKbps, w.transmitKbps, w.generation, w.band);
    };
    if (view.networkName == name && view.wifi.has_value() == details.has_value()
        && (!details || fields(*view.wifi) == fields(*details)))
        return;
    view.wifi = details;
    view.networkName = name.toString();
    if (ifindex == m_selected)
        showWifi(view);
}

const NetworkSeries *NetworkPage::series(int ifindex) const
{
    const auto view = m_adapters.find(ifindex);
    return view == m_adapters.end() ? nullptr : &view->second.series;
}

void NetworkPage::rebuildSwitcher()
{
    const QSignalBlocker blocker(m_switcher);
    m_switcher->clear();
    for (const auto &adapter : m_inventory.adapters) {
        auto label = kindText(adapter.kind);
        if (adapter.labelNumber)
            label = tr("%1 %2").arg(label, locale().toString(adapter.labelNumber));
        if (!adapter.connected)
            label = tr("%1 (%2)").arg(label, tr("Not connected"));
        m_switcher->addItem(label, adapter.ifindex);
        m_switcher->setItemData(m_switcher->count() - 1, label, Qt::ToolTipRole);
    }
    m_switcher->setCurrentIndex(m_switcher->findData(m_selected));
}

void NetworkPage::showAdapter()
{
    const auto adapter = std::ranges::find(m_inventory.adapters, m_selected, &NetworkAdapter::ifindex);
    const bool hasAdapter = adapter != m_inventory.adapters.end();
    m_contents->setVisible(hasAdapter);
    m_empty->setVisible(!hasAdapter);
    if (!hasAdapter) {
        m_graph->sync(nullptr, m_end);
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
    const auto &view = m_adapters.at(m_selected);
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
    m_end = end;
    showHistory();
}

void NetworkPage::showHistory()
{
    const auto *view = series(m_selected);
    m_graph->sync(view ? &view->history : nullptr, m_end);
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
