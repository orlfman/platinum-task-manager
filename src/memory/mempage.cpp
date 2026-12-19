// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mempage.h"
#include "ui/graphhover_p.h"
#include "ui/labeltips_p.h"
#include "memdata.h"
#include "ui/memorysize_p.h"

#include <QLabel>
#include <QGridLayout>
#include <QPainter>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <tuple>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
QColor memoryFill(const QPalette &palette)
{
    auto fill = palette.color(QPalette::Active, QPalette::Highlight);
    fill.setAlpha(158);
    return fill;
}

const auto dash = u"—"_s;

QString sizeText(quint64 kib, const QLocale &locale)
{
    return readableSize(kib, locale, MemorySizeStyle::Graph);
}

QString exactSize(quint64 kib, const QLocale &locale)
{
    return MemoryPage::tr("%1 (%2 KiB, binary units)").arg(sizeText(kib, locale), locale.toString(kib));
}

QString bytesText(quint64 bytes, const QLocale &locale)
{
    return sizeText(bytes ? std::max<quint64>(1, bytes / 1024 + (bytes % 1024 >= 512)) : 0, locale);
}

QString exactBytes(quint64 bytes, const QLocale &locale)
{
    return MemoryPage::tr("%1 (%2 bytes, binary units)").arg(bytesText(bytes, locale), locale.toString(bytes));
}

QString tipText(const QString &text, bool wrap = true)
{
    if (text.isEmpty())
        return {};
    auto html = text.toHtmlEscaped();
    if (wrap)
        return u"<qt>"_s + html.replace(u'\n', u"<br>"_s) + u"</qt>"_s;
    return u"<qt><pre style='white-space: pre; font-family: sans-serif'>"_s + html + u"</pre></qt>"_s;
}

class DetailValue final : public QLabel
{
public:
    std::function<QString()> tooltip;
    Hover hover;
    bool wrapTip = true;

    void sync(const QString &value)
    {
        if (text() != value)
            setText(value);
    }

protected:
    bool event(QEvent *event) override
    {
        if (!wrapTip && event->type() == QEvent::ToolTip) {
            // Give the per-slot lines the page's full width on Wayland.
            const auto *help = static_cast<const QHelpEvent *>(event);
            const auto origin = parentWidget()->mapToGlobal(QPoint());
            QHelpEvent anchored(QEvent::ToolTip, help->pos(), {origin.x(), help->globalY()});
            return hover.handle(this, &anchored, [this](QPoint) { return tipText(tooltip(), false); },
                                [this] { return labelTextArea(this); });
        }
        if (tooltip && hover.handle(this, event, [this](QPoint) { return tipText(tooltip(), wrapTip); },
                                    [this] { return labelTextArea(this); }))
            return true;
        return QLabel::event(event);
    }
};
}

class MemoryPage::Graph final : public QWidget
{
public:
    explicit Graph(const MemoryHistory &history) : m_history(&history)
    {
        setObjectName(u"memoryGraph"_s);
        m_polygon.reserve(MemoryHistory::Capacity + 2);
        updateColors();
    }

    void useHistory(const MemoryHistory &history)
    {
        m_history = &history;
        m_dirty = true;
    }

    void sync(qint64 end, std::optional<quint64> total)
    {
        if (!m_dirty && m_end == end && m_total == total)
            return;
        m_dirty = false;
        m_end = end;
        m_total = total;
        refreshText();
        if (isVisible())
            update();
    }

    void refreshText()
    {
        std::optional<quint64> newest, low, high;
        for (int i = 0; i < m_history->size(); ++i) {
            const auto &point = (*m_history)[i];
            if (!withinSpan(point))
                continue;
            newest = point.inUseKib;
            if (!newest)
                continue;
            low = std::min(low.value_or(*newest), *newest);
            high = std::max(high.value_or(*newest), *newest);
        }
        const auto loc = locale();
        const auto text = [&loc](std::optional<quint64> value) {
            return value ? readableSize(*value, loc, MemorySizeStyle::Graph) : u"—"_s;
        };
        const auto description = MemoryPage::tr("Current %1, minimum %2, maximum %3")
            .arg(text(newest), text(low), text(high));
        if (accessibleDescription() != description)
            setAccessibleDescription(description);
        m_hover.refresh(this);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const int right = width() - 1;
        const int bottom = height() - 1;
        QPainter painter(this);
        painter.setPen(m_grid);
        for (int quarter : {1, 2, 3}) {
            const int y = qRound(bottom * (quarter / 4.));
            painter.drawLine(0, y, right, y);
        }

        const auto total = m_total.value_or(0);
        if (total == 0)
            return;
        for (int i = 0; i < m_history->size();) {
            const auto &first = (*m_history)[i];
            if (!first.inUseKib || !withinSpan(first)) {
                ++i;
                continue;
            }
            const int begin = i++;
            while (i < m_history->size() && (*m_history)[i].inUseKib
                   && !(*m_history)[i].breakBefore && (*m_history)[i].timeMs <= m_end)
                ++i;
            m_polygon.resize(0);
            for (int j = begin; j < i; ++j) {
                const auto &point = (*m_history)[j];
                const double x = (1. - double(m_end - point.timeMs) / MemoryHistory::SpanMs) * right;
                const double y = (1. - double(std::min(*point.inUseKib, total)) / total) * bottom;
                m_polygon.append(QPointF(x, y));
            }
            m_polygon.append(QPointF(m_polygon.last().x(), bottom));
            m_polygon.append(QPointF(m_polygon.first().x(), bottom));
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_fill);
            painter.drawPolygon(m_polygon);
            m_polygon.resize(i - begin);
            painter.setPen(m_outline);
            painter.setBrush(Qt::NoBrush);
            if (m_polygon.size() == 1)
                painter.drawPoint(m_polygon.first());
            else
                painter.drawPolyline(m_polygon);
        }
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::PaletteChange)
            updateColors();
        if (m_hover.handle(this, event, [this](QPoint point) { return tooltip(point); }))
            return true;
        return QWidget::event(event);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        m_hover.refresh(this);
    }

private:
    bool withinSpan(const MemoryPoint &point) const
    {
        return point.timeMs > m_end - MemoryHistory::SpanMs && point.timeMs <= m_end;
    }

    QString tooltip(QPoint pos) const
    {
        if (!m_total.value_or(0) || width() < 2 || pos.x() < 0 || pos.x() >= width())
            return {};
        constexpr auto span = MemoryHistory::SpanMs;
        const auto time = m_end - span + qRound64(double(pos.x()) * span / (width() - 1));
        const auto *point = nearestHistoryPoint<MemoryPoint>(m_history->size(),
            [this](qsizetype i) -> const MemoryPoint & { return (*m_history)[i]; },
            [](const MemoryPoint &pt) { return pt.inUseKib.has_value(); }, m_end, time, span);
        if (!point)
            return {};
        const auto loc = locale();
        return MemoryPage::tr("%1 s ago: %2\n%3 KiB").arg(
            historyPointAge(m_end, *point, loc), readableSize(*point->inUseKib, loc, MemorySizeStyle::Graph),
            loc.toString(*point->inUseKib));
    }

    void updateColors()
    {
        m_grid = palette().color(QPalette::Mid);
        m_fill = memoryFill(palette());
        m_outline = palette().color(QPalette::Text);
        m_outline.setAlpha(122);
    }

    const MemoryHistory *m_history;
    qint64 m_end = 0;
    bool m_dirty = false;
    std::optional<quint64> m_total;
    QPolygonF m_polygon;
    Hover m_hover;
    QColor m_grid, m_fill, m_outline;
};

namespace
{
class CompositionBar final : public QWidget
{
public:
    CompositionBar()
    {
        setObjectName(u"memoryCompositionBar"_s);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        updateColors();
    }

    QSize sizeHint() const override { return {0, fontMetrics().height() + 2}; }

    void setAmounts(const MemoryPageSnapshot &snapshot, const QLocale &locale)
    {
        const auto total = snapshot.inUse ? snapshot.meminfo.summary.total.value_or(0) : 0;
        const std::array<quint64, 4> amounts{snapshot.inUse.value_or(0),
                                            snapshot.modified, snapshot.standby, snapshot.free};
        const auto memFree = snapshot.meminfo.summary.free;
        if (m_total == total && m_amounts == amounts && m_memFree == memFree)
            return;
        const bool widthsChanged = m_total != total || m_amounts != amounts;
        m_total = total;
        m_amounts = amounts;
        m_memFree = memFree;
        if (widthsChanged)
            updateEdges();
        format(locale);
    }

    void format(const QLocale &locale)
    {
        m_locale = locale;
        QString description;
        if (m_total) {
            const auto names = segmentNames();
            for (size_t i = 0; i < names.size(); ++i) {
                if (i)
                    description += u" · "_s;
                description += MemoryPage::tr("%1: %2").arg(names[i], sizeText(m_amounts[i], locale));
            }
        } else {
            description = MemoryPage::tr("Unavailable");
        }
        if (accessibleDescription() != description)
            setAccessibleDescription(description);
        m_hover.refresh(this);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        const auto dpr = devicePixelRatioF();
        if (!m_total) {
            painter.fillRect(rect(), m_colors.back());
        } else {
            for (size_t i = 0; i < m_colors.size(); ++i) {
                const qreal left = m_edges[i] / dpr;
                const qreal right = i + 1 == m_colors.size() ? width() : m_edges[i + 1] / dpr;
                if (right > left && m_edges[i + 1] > m_edges[i])
                    painter.fillRect(QRectF(left, 0, right - left, height()), m_colors[i]);
            }
        }
        painter.fillRect(QRectF(0, 0, width(), 1 / dpr), m_border);
        painter.fillRect(QRectF(0, height() - 1 / dpr, width(), 1 / dpr), m_border);
    }

    bool event(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::PaletteChange:
            updateColors();
            update();
            break;
        case QEvent::DevicePixelRatioChange:
            updateEdges();
            break;
        default:
            break;
        }
        if (m_hover.handle(this, event, [this](QPoint point) { return tipText(tooltip(segmentAt(point.x()))); }))
            return true;
        return QWidget::event(event);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        updateEdges();
    }

private:
    static std::array<QString, 4> segmentNames()
    {
        return {MemoryPage::tr("In use"), MemoryPage::tr("Modified"),
                MemoryPage::tr("Standby"), MemoryPage::tr("Free")};
    }

    void updateEdges()
    {
        std::array<int, 5> edges{};
        const auto pixels = qRound(width() * devicePixelRatioF());
        if (m_total) {
            // Round cumulative positions so the four widths fill the bar.
            quint64 start = 0;
            for (size_t i = 0; i < 3; ++i) {
                start += m_amounts[i];
                edges[i + 1] = int(std::lround(static_cast<long double>(start) * pixels / m_total));
            }
        }
        edges.back() = pixels;
        const auto previousHover = m_hover.owns(this) ? segmentAt(m_hover.position().x()) : -1;
        if (m_edges != edges) {
            m_edges = edges;
            update();
        }

        // Reserve a few logical pixels for even a zero-width segment. Keep
        // the regions disjoint and keep wide regions centered on their paint.
        const int minimum = std::min(8, width() / 4);
        m_hoverEdges.back() = width();
        for (size_t i = 1; i < 4; ++i)
            m_hoverEdges[i] = std::clamp(qRound(m_edges[i] / devicePixelRatioF()),
                                        m_hoverEdges[i - 1] + minimum, width() - int(4 - i) * minimum);
        if (previousHover >= 0 && previousHover != segmentAt(m_hover.position().x()))
            m_hover.refresh(this);
    }

    int segmentAt(int x) const
    {
        if (!m_total || x < 0 || x >= m_hoverEdges.back())
            return -1;
        return int(std::upper_bound(m_hoverEdges.begin() + 1, m_hoverEdges.end(), x) - m_hoverEdges.begin()) - 1;
    }

    QString tooltip(int segment) const
    {
        if (segment < 0)
            return {};
        const auto names = segmentNames();
        auto tip = MemoryPage::tr("%1: %2").arg(names[segment], exactSize(m_amounts[segment], m_locale));
        switch (segment) {
        case 0:
            tip += MemoryPage::tr("\nUsed by programs and the kernel.");
            break;
        case 1:
            tip += MemoryPage::tr("\nChanged file data waiting to be written to disk.");
            break;
        case 2:
            tip += MemoryPage::tr("\nCache the kernel can give back after keeping its reserve."
                                  "\nLinux also counts Modified as part of Available.");
            break;
        case 3:
            tip += MemoryPage::tr("\nMemory that is unused.");
            if (m_memFree && *m_memFree != m_amounts[3])
                tip += MemoryPage::tr("\nReported MemFree: %1").arg(exactSize(*m_memFree, m_locale));
            break;
        }
        return tip;
    }

    void updateColors()
    {
        const auto base = palette().color(QPalette::Base);
        const auto text = palette().color(QPalette::Text);
        const auto blend = [&](qreal weight) {
            return QColor::fromRgbF(base.redF() + (text.redF() - base.redF()) * weight,
                                    base.greenF() + (text.greenF() - base.greenF()) * weight,
                                    base.blueF() + (text.blueF() - base.blueF()) * weight);
        };
        m_colors = {memoryFill(palette()), blend(.78), blend(.24), base};
        m_border = text;
        m_border.setAlpha(90);
    }

    quint64 m_total = 0;
    std::array<quint64, 4> m_amounts{};
    std::optional<quint64> m_memFree;
    std::array<int, 5> m_edges{}, m_hoverEdges{};
    std::array<QColor, 4> m_colors;
    QColor m_border;
    QLocale m_locale;
    Hover m_hover;
};

bool sameModule(const MemoryModule &a, const MemoryModule &b)
{
    const auto fields = [](const MemoryModule &m) {
        return std::tie(m.slot, m.present, m.sizeBytes, m.speedMts, m.configuredSpeedMts, m.rank,
                        m.configuredVoltage, m.locator, m.type, m.manufacturer, m.partNumber);
    };
    return fields(a) == fields(b);
}
}

class MemoryPage::Details final : public QWidget
{
public:
    explicit Details(MemoryPage *page) : QWidget(page)
    {
        setObjectName(u"memoryDetails"_s);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        auto *composition = new QHBoxLayout;
        composition->setSpacing(8);
        m_composition = new QLabel;
        composition->addWidget(m_composition);
        m_bar = new CompositionBar;
        composition->addWidget(m_bar, 1);
        layout->addLayout(composition);

        auto *columns = new QHBoxLayout;
        columns->setSpacing(12);
        auto *left = new QGridLayout;
        left->setVerticalSpacing(1);
        left->setHorizontalSpacing(8);
        left->setColumnStretch(0, 1);
        left->setColumnStretch(1, 1);
        auto *right = new QGridLayout;
        right->setVerticalSpacing(2);
        right->setHorizontalSpacing(8);
        right->setColumnStretch(1, 1);
        right->setAlignment(Qt::AlignTop);
        constexpr std::array<const char *, Count> objectNames{
            "memoryInUse", "memoryAvailable", "memoryCommitted", "memoryCached",
            "memoryKernelReclaimable", "memoryKernelUnreclaimable", "memorySwap", "memoryPressure",
            "memorySpeed", "memorySlots", "memoryFormFactor", "memoryReserved", "memoryDimmTemperature"
        };
        for (int i = 0; i < Count; ++i) {
            auto *caption = m_captions[i] = new QLabel;
            auto *value = m_values[i] = new DetailValue;
            value->setObjectName(QLatin1StringView(objectNames[i]));
            caption->setObjectName(value->objectName() + u"Caption"_s);
            for (auto *label : {caption, static_cast<QLabel *>(value)}) {
                label->setTextFormat(Qt::PlainText);
                label->setWordWrap(true);
                label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
                label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            }
            value->tooltip = [this, i] { return tooltip(Field(i)); };
            value->wrapTip = i != Slots;
            if (i < Speed) {
                left->addWidget(caption, 2 * (i / 2), i % 2);
                left->addWidget(value, 2 * (i / 2) + 1, i % 2);
            } else {
                right->addWidget(caption, i - Speed, 0);
                right->addWidget(value, i - Speed, 1);
                setRowVisible(Field(i), false);
            }
        }
        right->setColumnStretch(0, 2);
        columns->addLayout(left, 3);
        columns->addLayout(right, 2);
        layout->addLayout(columns);
    }

    void apply(const MemoryPageSnapshot &snapshot)
    {
        const auto &old = m_snapshot;
        const bool first = !m_sampled;
        const bool modules = first || old.speedMts != snapshot.speedMts || old.slotsUsed != snapshot.slotsUsed
            || old.slotsTotal != snapshot.slotsTotal || old.formFactors != snapshot.formFactors
            || (!old.modules.isSharedWith(snapshot.modules)
                && !std::ranges::equal(old.modules, snapshot.modules, sameModule));
        const auto some10 = [](const MemoryPressure &pressure) -> std::optional<double> {
            return pressure.some ? std::optional(pressure.some->avg10) : std::nullopt;
        };
        const auto &a = old.meminfo;
        const auto &b = snapshot.meminfo;
        const std::array<bool, Speed> changed{
            old.inUse != snapshot.inUse || old.compressed.ramBytes != snapshot.compressed.ramBytes,
            old.available != snapshot.available,
            a.committed != b.committed || a.commitLimit != b.commitLimit
                || old.commitLimitEnforced != snapshot.commitLimitEnforced,
            old.cached != snapshot.cached,
            old.kernelReclaimable != snapshot.kernelReclaimable,
            old.kernelUnreclaimable != snapshot.kernelUnreclaimable,
            a.swapTotal != b.swapTotal || old.swapUsedKib != snapshot.swapUsedKib,
            some10(old.pressure) != some10(snapshot.pressure)
                || old.pressure.full.has_value() != snapshot.pressure.full.has_value(),
        };
        const bool reserved = first || old.reservedKib != snapshot.reservedKib;
        const bool dimm = first || old.hottestDimmDegrees != snapshot.hottestDimmDegrees
            || old.dimms.isEmpty() != snapshot.dimms.isEmpty();
        m_snapshot = snapshot;
        m_sampled = true;
        const auto locale = parentWidget()->locale();
        for (int i = 0; i < Speed; ++i)
            if (first || changed[i])
                updateValue(Field(i), locale);
        if (modules)
            formatModules(locale);
        if (reserved)
            updateValue(Reserved, locale);
        if (dimm)
            updateValue(Dimm, locale);
        m_bar->setAmounts(snapshot, locale);
        refreshTip();
    }

    void retranslate()
    {
        m_composition->setText(MemoryPage::tr("Composition"));
        m_bar->setAccessibleName(MemoryPage::tr("Memory composition"));
        const std::array<QString, Count> captions{
            MemoryPage::tr("In use (Compressed)"), MemoryPage::tr("Available"), MemoryPage::tr("Committed"), MemoryPage::tr("Cached"),
            MemoryPage::tr("Kernel reclaimable"), MemoryPage::tr("Kernel unreclaimable"), MemoryPage::tr("Swap"), MemoryPage::tr("Pressure"),
            MemoryPage::tr("Speed"), MemoryPage::tr("Slots used"), MemoryPage::tr("Form factor"), MemoryPage::tr("Reserved"), MemoryPage::tr("DIMM temperature")
        };
        for (int i = 0; i < Count; ++i) {
            m_captions[i]->setText(captions[i]);
            m_values[i]->setAccessibleName(captions[i]);
        }
        format();
    }

    void format()
    {
        const auto locale = parentWidget()->locale();
        for (int i = 0; i < Speed; ++i)
            updateValue(Field(i), locale);
        formatModules(locale);
        updateValue(Reserved, locale);
        updateValue(Dimm, locale);
        m_bar->format(locale);
        refreshTip();
    }

    void updateFont(const QFont &font)
    {
        auto large = font;
        if (large.pointSizeF() > 0)
            large.setPointSizeF(large.pointSizeF() + 2);
        else
            large.setPixelSize(large.pixelSize() + 3);
        for (int i = 0; i < Speed; ++i)
            if (m_values[i]->font() != large)
                m_values[i]->setFont(large);
        m_bar->updateGeometry();
    }

private:
    enum Field { InUse, Available, Committed, Cached, Reclaimable, Unreclaimable, Swap, Pressure,
                 Speed, Slots, Form, Reserved, Dimm, Count };

    void setRowVisible(Field field, bool visible)
    {
        if (m_values[field]->isHidden() == !visible)
            return;
        m_values[field]->setVisible(visible);
        m_captions[field]->setVisible(visible);
    }

    void refreshTip()
    {
        for (auto *label : m_values) {
            if (label->hover.owns(label)) {
                label->hover.refresh(label);
                break;
            }
        }
    }

    QString speedText(quint64 speed, const QLocale &locale) const
    {
        return MemoryPage::tr("%1 MT/s").arg(locale.toString(speed));
    }

    void updateValue(Field field, const QLocale &locale)
    {
        if (!m_sampled && field < Speed) {
            m_values[field]->sync(MemoryPage::tr("Reading…"));
            return;
        }
        const auto &s = m_snapshot;
        const auto &info = s.meminfo;
        const auto size = [&](std::optional<quint64> kib) { return kib ? sizeText(*kib, locale) : QString(dash); };
        QString text = dash;
        switch (field) {
        case InUse:
            if (s.inUse)
                text = MemoryPage::tr("%1 (%2)").arg(size(s.inUse), bytesText(s.compressed.ramBytes, locale));
            break;
        case Available: text = size(s.available); break;
        case Committed:
            text = size(info.committed);
            if (info.committed && s.commitLimitEnforced)
                text = MemoryPage::tr("%1 / %2").arg(text, size(info.commitLimit));
            break;
        case Cached: text = size(s.cached); break;
        case Reclaimable: text = size(s.kernelReclaimable); break;
        case Unreclaimable:
            setRowVisible(field, s.kernelUnreclaimable.has_value());
            text = size(s.kernelUnreclaimable);
            break;
        case Swap:
            if (info.swapTotal == 0)
                text = MemoryPage::tr("None");
            else if (s.swapUsedKib && info.swapTotal)
                text = MemoryPage::tr("%1 of %2").arg(size(s.swapUsedKib), size(info.swapTotal));
            break;
        case Pressure:
            setRowVisible(field, s.pressure.some || s.pressure.full);
            if (s.pressure.some)
                text = MemoryPage::tr("%1%").arg(locale.toString(s.pressure.some->avg10, 'f', 1));
            break;
        case Speed:
            setRowVisible(field, s.speedMts.has_value());
            if (s.speedMts)
                text = speedText(*s.speedMts, locale);
            break;
        case Slots:
            setRowVisible(field, s.slotsTotal > 0);
            if (s.slotsTotal > 0)
                text = MemoryPage::tr("%1 of %2").arg(locale.toString(s.slotsUsed), locale.toString(s.slotsTotal));
            break;
        case Form:
            setRowVisible(field, !s.formFactors.isEmpty());
            text = s.formFactors.join(MemoryPage::tr(", "));
            break;
        case Reserved:
            setRowVisible(field, s.reservedKib.has_value());
            text = size(s.reservedKib);
            break;
        case Dimm:
            setRowVisible(field, !s.dimms.isEmpty() || s.hottestDimmDegrees.has_value());
            text = s.hottestDimmDegrees ? MemoryPage::tr("%1 °C").arg(locale.toString(*s.hottestDimmDegrees)) : MemoryPage::tr("Unavailable");
            break;
        case Count: break;
        }
        m_values[field]->sync(text);
    }

    void formatModules(const QLocale &locale)
    {
        for (const auto field : {Speed, Slots, Form})
            updateValue(field, locale);
        QStringList speeds, slotsUsed;
        for (const auto &module : std::as_const(m_snapshot.modules)) {
            if (!module.present)
                continue;
            const auto name = module.locator.isEmpty() ? MemoryPage::tr("Slot %1").arg(locale.toString(module.slot)) : module.locator;
            QStringList entries;
            if (const auto bytes = module.sizeBytes)
                entries << (*bytes % 1024 == 0 ? exactSize(*bytes / 1024, locale) : exactBytes(*bytes, locale));
            if (!module.type.isEmpty())
                entries << module.type;
            const auto speed = module.runningSpeed();
            if (speed)
                entries << speedText(*speed, locale);
            if (!module.manufacturer.isEmpty())
                entries << module.manufacturer;
            if (!module.partNumber.isEmpty())
                entries << module.partNumber;
            if (module.rank)
                entries << MemoryPage::tr("Rank %1").arg(locale.toString(*module.rank));
            if (module.configuredVoltage)
                entries << MemoryPage::tr("%1 V").arg(locale.toString(*module.configuredVoltage, 'f', 2));
            slotsUsed << (entries.isEmpty() ? name : MemoryPage::tr("%1: %2").arg(name, entries.join(MemoryPage::tr(" · "))));

            auto detail = speed ? speedText(*speed, locale) : MemoryPage::tr("speed unavailable");
            if (module.speedMts && speed && module.speedMts != speed)
                detail += MemoryPage::tr(" (rated %1)").arg(speedText(*module.speedMts, locale));
            speeds << MemoryPage::tr("%1: %2").arg(name, detail);
        }
        m_slotsTip = slotsUsed.join(u'\n');
        m_speedTip = speeds.join(u'\n');
    }

    QString tooltip(Field field) const;
    QString inUseTip(const QLocale &locale) const;
    QString swapTip(const QLocale &locale) const;
    QString pressureTip(const QLocale &locale) const;
    QString dimmTip(const QLocale &locale) const;

    MemoryPageSnapshot m_snapshot;
    std::array<QLabel *, Count> m_captions{};
    std::array<DetailValue *, Count> m_values{};
    CompositionBar *m_bar;
    QLabel *m_composition;
    QString m_speedTip, m_slotsTip;
    bool m_sampled = false;
};

QString MemoryPage::Details::tooltip(Field field) const
{
    if (!m_sampled)
        return {};
    const auto &s = m_snapshot;
    const auto &m = s.meminfo;
    const auto locale = parentWidget()->locale();
    switch (field) {
    case InUse: return inUseTip(locale);
    case Available:
        if (s.available)
            return MemoryPage::tr("%1\nMemory available for new work without swapping.").arg(exactSize(*s.available, locale));
        break;
    case Committed:
        if (m.committed) {
            auto result = MemoryPage::tr("Committed: %1").arg(exactSize(*m.committed, locale));
            if (m.commitLimit)
                result += MemoryPage::tr("\nCommit limit: %1").arg(exactSize(*m.commitLimit, locale));
            if (s.commitLimitEnforced)
                result += MemoryPage::tr(" (enforced)");
            else if (!s.overcommit)
                result += MemoryPage::tr("\nThe overcommit mode is unavailable.");
            else if (*s.overcommit != 2)
                result += MemoryPage::tr("\nThe limit is not enforced in this mode.");
            else
                result += MemoryPage::tr("\nNo nonzero commit limit was reported.");
            return result;
        }
        break;
    case Cached:
        if (s.cached) {
            auto result = MemoryPage::tr("%1\nPage cache, buffers and reclaimable slab. This includes the reclaimable slab "
                             "reported under Kernel reclaimable and shared memory such as tmpfs and GPU buffers. "
                             "Shared memory cannot simply be dropped.").arg(exactSize(*s.cached, locale));
            if (m.shmem)
                result += MemoryPage::tr("\nShared memory: %1").arg(exactSize(*m.shmem, locale));
            return result;
        }
        break;
    case Reclaimable:
        if (s.kernelReclaimable)
            return MemoryPage::tr("%1\nKernel allocations that can be reclaimed. Uses reclaimable slab when "
                      "the broader kernel reclaimable counter is unavailable.")
                .arg(exactSize(*s.kernelReclaimable, locale));
        break;
    case Unreclaimable:
        if (s.kernelUnreclaimable) {
            auto result = MemoryPage::tr("%1\nIncludes the reported unreclaimable slab, kernel stacks, page tables "
                             "and per-CPU allocations. Excludes memory allocated directly by drivers and GPU memory.")
                .arg(exactSize(*s.kernelUnreclaimable, locale));
            if (m.vmallocUsed)
                result += MemoryPage::tr("\nVmalloc used: %1. Reported separately because it can include kernel stacks.")
                    .arg(exactSize(*m.vmallocUsed, locale));
            return result;
        }
        break;
    case Swap: return swapTip(locale);
    case Pressure: return pressureTip(locale);
    case Speed: return m_speedTip;
    case Slots: return m_slotsTip;
    case Form: return s.formFactors.join(MemoryPage::tr(", "));
    case Reserved:
        if (s.reservedKib)
            return MemoryPage::tr("%1\nInstalled memory outside the usable total. It can include memory reserved "
                      "by firmware, memory set aside for integrated graphics and memory reserved by the kernel at boot.")
                .arg(exactSize(*s.reservedKib, locale));
        break;
    case Dimm: return dimmTip(locale);
    case Count: break;
    }
    return {};
}

QString MemoryPage::Details::inUseTip(const QLocale &locale) const
{
    const auto &s = m_snapshot;
    const auto &m = s.meminfo;
    QStringList lines;
    if (s.inUse)
        lines << MemoryPage::tr("In use: %1").arg(exactSize(*s.inUse, locale));
    const auto &compressed = s.compressed;
    lines << MemoryPage::tr("RAM used by compressed swap: %1").arg(exactBytes(compressed.ramBytes, locale));
    lines << MemoryPage::tr("Compressed data (zram payload): %1").arg(exactBytes(compressed.compressedBytes, locale));
    if (m.zswap && *m.zswap)
        lines << MemoryPage::tr("Zswap pool RAM: %1").arg(exactSize(*m.zswap, locale));
    lines << MemoryPage::tr("Data stored before compression: %1").arg(exactBytes(compressed.storedBytes, locale));
    if (const auto ratio = compressed.effectiveRatio())
        lines << MemoryPage::tr("Effective ratio: %1 : 1").arg(locale.toString(*ratio, 'f', 1));
    for (const auto &device : s.zram) {
        if (device.swap)
            continue;
        lines << (device.stats ? MemoryPage::tr("%1 (not swap): %2 RAM used").arg(device.name, exactBytes(device.stats->ramBytes, locale))
                              : MemoryPage::tr("%1 (not swap)").arg(device.name));
    }
    if (m.gpuActive)
        lines << MemoryPage::tr("GPU active: %1").arg(exactSize(*m.gpuActive, locale));
    if (m.gpuReclaim)
        lines << MemoryPage::tr("GPU reclaimable: %1").arg(exactSize(*m.gpuReclaim, locale));
    if (s.hugePagesKib && *s.hugePagesKib)
        lines << MemoryPage::tr("Huge page pool reserved: %1. The pool counts as used even when empty.")
            .arg(exactSize(*s.hugePagesKib, locale));
    if (s.zfsArcPresent)
        lines << MemoryPage::tr("ZFS ARC counts as in use in the kernel figures.");
    return lines.join(u'\n');
}

QString MemoryPage::Details::swapTip(const QLocale &locale) const
{
    const auto &s = m_snapshot;
    const auto &total = s.meminfo.swapTotal;
    if (!total)
        return {};
    if (*total == 0)
        return MemoryPage::tr("No swap is configured. Total: %1").arg(exactSize(0, locale));
    QStringList lines;
    if (s.swapUsedKib)
        lines << MemoryPage::tr("%1 of %2").arg(exactSize(*s.swapUsedKib, locale), exactSize(*total, locale));
    if (s.swaps) {
        for (const auto &device : *s.swaps)
            lines << (device.usedKib
                ? MemoryPage::tr("%1: %2 of %3").arg(device.path, exactSize(*device.usedKib, locale), exactSize(device.kib, locale))
                : MemoryPage::tr("%1: %2 total, used amount unavailable").arg(device.path, exactSize(device.kib, locale)));
    }
    for (const auto &device : s.zram) {
        if (device.swap && device.stats) {
            if (const auto ratio = device.stats->effectiveRatio())
                lines << MemoryPage::tr("%1 effective ratio: %2 : 1").arg(device.name, locale.toString(*ratio, 'f', 1));
        }
    }
    return lines.join(u'\n');
}

QString MemoryPage::Details::pressureTip(const QLocale &locale) const
{
    const auto &pressure = m_snapshot.pressure;
    QStringList lines;
    const auto averages = [&locale](const QString &label, const MemoryPressure::Average &value) {
        return MemoryPage::tr("%1: 10 s %2%, 60 s %3%, 300 s %4%")
            .arg(label, locale.toString(value.avg10, 'f', 2), locale.toString(value.avg60, 'f', 2),
                 locale.toString(value.avg300, 'f', 2));
    };
    if (pressure.some)
        lines << averages(MemoryPage::tr("Some"), *pressure.some);
    if (pressure.full)
        lines << averages(MemoryPage::tr("Full"), *pressure.full);
    lines << MemoryPage::tr("Some: at least one task was stalled waiting for memory.")
          << MemoryPage::tr("Full: all non-idle tasks were stalled waiting for memory.");
    return lines.join(u'\n');
}

QString MemoryPage::Details::dimmTip(const QLocale &locale) const
{
    const auto reason = [](int error) {
        switch (error) {
        case ETIMEDOUT: return MemoryPage::tr("the sensor timed out");
        case ENXIO:
        case ENODEV: return MemoryPage::tr("the sensor stopped responding");
        case EIO: return MemoryPage::tr("the sensor could not be read");
        case EINVAL: return MemoryPage::tr("the sensor returned an invalid reading");
        case EACCES: return MemoryPage::tr("the sensor could not be accessed");
        default: return MemoryPage::tr("the reading failed");
        }
    };
    QStringList lines;
    for (const auto &sensor : m_snapshot.dimms) {
        auto name = sensor.hwmon;
        if (!sensor.busAddress.isEmpty())
            name = MemoryPage::tr("%1 (%2)").arg(name, sensor.busAddress);
        if (sensor.quarterDegrees)
            lines << MemoryPage::tr("%1: %2 °C").arg(name, locale.toString(*sensor.quarterDegrees / 4.0, 'f', 2));
        else if (sensor.consecutiveFailures >= 3)
            lines << MemoryPage::tr("%1: readings stopped until Memory is reopened because %2.").arg(name, reason(sensor.error));
        else if (sensor.consecutiveFailures > 0)
            lines << MemoryPage::tr("%1: %2. The next scheduled read will retry.").arg(name, reason(sensor.error));
        else
            lines << MemoryPage::tr("%1: no temperature reading.").arg(name);
    }
    if (!lines.isEmpty())
        lines << MemoryPage::tr("Linux does not reliably identify which sensor belongs to each slot.");
    return lines.join(u'\n');
}

MemoryPage::MemoryPage(const MemoryHistory &history, QWidget *parent)
    : QWidget(parent)
    , m_liveHistory(&history)
{
    setObjectName(u"memoryPage"_s);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto *heading = new QHBoxLayout;
    m_title = new QLabel;
    heading->addWidget(m_title);
    m_headingValue = new QLabel;
    m_headingValue->setObjectName(u"memoryHeadingValue"_s);
    m_headingValue->setTextFormat(Qt::PlainText);
    m_headingValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_headingValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->addWidget(m_headingValue, 1);
    layout->addLayout(heading);

    auto *plot = new QVBoxLayout;
    plot->setSpacing(0);
    m_scale = new QLabel;
    m_scale->setObjectName(u"memoryGraphScale"_s);
    m_scale->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_scale->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    plot->addWidget(m_scale);
    m_graph = new Graph(history);
    plot->addWidget(m_graph, 1);
    m_caption = new QLabel;
    m_caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    plot->addWidget(m_caption);
    layout->addLayout(plot, 1);
    m_details = new Details(this);
    layout->addWidget(m_details);
    updateHeights();
    retranslate();
}

void MemoryPage::setSnapshot(const MemoryPageSnapshot &snapshot, qint64 end)
{
    if (!m_preview)
        applySnapshot(snapshot, end);
}

void MemoryPage::setView(const MemoryPageSnapshot &snapshot, const MemoryHistory &history, qint64 end)
{
    m_preview = true;
    m_graph->useHistory(history);
    applySnapshot(snapshot, end);
}

void MemoryPage::applySnapshot(const MemoryPageSnapshot &snapshot, qint64 end)
{
    if (m_reading || m_total != snapshot.meminfo.summary.total || m_installed != snapshot.installedKib
        || m_moduleType != snapshot.moduleType) {
        m_reading = false;
        m_total = snapshot.meminfo.summary.total;
        m_installed = snapshot.installedKib;
        m_moduleType = snapshot.moduleType;
        updateHeading();
    }
    m_details->apply(snapshot);
    showHistoryThrough(end, m_total);
}

void MemoryPage::setHistoryFrozen(bool frozen)
{
    if (m_preview || frozen == bool(m_frozenHistory))
        return;
    // Keep the displayed end and scale even as the live ring rolls over.
    m_frozenHistory = frozen ? std::make_unique<MemoryHistory>(*m_liveHistory) : nullptr;
    m_graph->useHistory(m_frozenHistory ? *m_frozenHistory : *m_liveHistory);
}

void MemoryPage::showHistoryThrough(qint64 end, std::optional<quint64> total)
{
    // A quick visit to another page can leave the ring behind our seed.
    if (!m_preview && m_historyEnd && end < *m_historyEnd)
        return;
    m_historyEnd = end;
    if (m_scaleTotal != total) {
        m_scaleTotal = total;
        updateScale();
    }
    m_graph->sync(end, total);
}

void MemoryPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (!m_graph)
        return;
    switch (event->type()) {
    case QEvent::LanguageChange:
        retranslate();
        break;
    case QEvent::LocaleChange:
        updateHeading();
        updateScale();
        m_details->format();
        m_graph->refreshText();
        break;
    case QEvent::FontChange:
    case QEvent::ApplicationFontChange:
    case QEvent::StyleChange:
        updateHeights();
        break;
    default:
        break;
    }
}

void MemoryPage::retranslate()
{
    m_title->setText(tr("Memory"));
    const auto caption = tr("In use over 2 minutes");
    m_caption->setText(caption);
    m_graph->setAccessibleName(caption);
    m_scale->setAccessibleName(tr("Usable memory"));
    updateHeading();
    updateScale();
    m_details->retranslate();
    m_graph->refreshText();
}

void MemoryPage::updateHeading()
{
    const auto size = m_installed ? m_installed : m_total;
    if (!size) {
        m_headingValue->setText(m_reading ? tr("Reading…") : tr("Unavailable"));
        m_headingValue->setToolTip({});
        return;
    }
    auto text = readableSize(*size, locale(), m_installed ? MemorySizeStyle::Installed : MemorySizeStyle::Graph);
    if (m_installed && !m_moduleType.isEmpty())
        text = tr("%1 %2").arg(text, m_moduleType);
    m_headingValue->setText(text);
    m_headingValue->setToolTip(m_installed ? tr("Installed memory: %1 KiB (binary units)").arg(locale().toString(*size))
                                          : tr("Usable memory: %1 KiB (binary units)").arg(locale().toString(*size)));
}

void MemoryPage::updateScale()
{
    m_scale->setText(m_scaleTotal ? readableSize(*m_scaleTotal, locale(), MemorySizeStyle::Graph) : u"—"_s);
    m_scale->setToolTip(m_scaleTotal ? tr("Usable memory: %1 KiB (binary units)").arg(locale().toString(*m_scaleTotal))
                                    : QString());
}

void MemoryPage::updateHeights()
{
    const auto line = fontMetrics().lineSpacing();
    m_graph->setMinimumHeight(6 * line);
    m_details->updateFont(font());
}
}
