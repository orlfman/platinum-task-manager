// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mempage.h"
#include "graphhover_p.h"
#include "memdata.h"
#include "memorysize_p.h"

#include <QLabel>
#include <QPainter>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace About
{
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
        m_fill = palette().color(QPalette::Active, QPalette::Highlight);
        m_fill.setAlpha(158);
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

MemoryPage::MemoryPage(const MemoryHistory &history, QWidget *parent) : QWidget(parent)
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
    m_detailsSpace = new QSpacerItem(0, 0);
    layout->addItem(m_detailsSpace);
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
    showHistoryThrough(end, m_total);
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
    m_detailsSpace->changeSize(0, 7 * line, QSizePolicy::Minimum, QSizePolicy::Fixed);
    layout()->invalidate();
}
}
