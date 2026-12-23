// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "detaillabel_p.h"
#include "graphcolors_p.h"
#include "graphhover_p.h"
#include "historyring.h"

#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QWidget>

#include <algorithm>
#include <array>

namespace About
{
// The first series is the accent, the second the accent's second colour,
// whose dash still tells them apart where the two colours come out close.
// Read from the Active group because callers cache them: a palette change can
// arrive while the window is inactive, and no PaletteChange follows when
// it is activated again (#344, the CPU page's #60).
inline std::array<QColor, 2> seriesColors(const QPalette &palette)
{
    const auto accent = palette.color(QPalette::Active, QPalette::Highlight);
    return {accent, secondaryGraphColor(accent)};
}

// Made once per palette change, so painting copies it without allocating.
// Light enough that where both graph fills overlap, both still show.
inline QBrush graphFill(QColor color)
{
    constexpr int FillAlpha = 40;
    color.setAlpha(FillAlpha);
    return QBrush(color);
}

// A sample of one graph series beside its readout, spanning the caption
// and the value: the series' line on the leading edge (the second dashed, so
// the two differ without colour) with a strip of its fill.
class LegendMark final : public QWidget
{
public:
    explicit LegendMark(bool second, const QString &name) : m_second(second)
    {
        setObjectName(name);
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
        const auto color = seriesColors(palette())[m_second];
        m_pen = QPen(color, LineWidth, m_second ? Qt::DashLine : Qt::SolidLine, Qt::FlatCap);
        m_fill = graphFill(color);
        update();
    }

    bool m_second;
    QPen m_pen;
    QBrush m_fill;
};

// Two minutes of one or two series that share a scale. Series says what they
// are:
//   using Point = ...;                  // with timeMs, cadenceMs and breakBefore
//   static constexpr int Lines = ...;   // 1 or 2
//   static constexpr double MinimumScale = ...;
//   static double value(const Point &, int line);  // negative: a gap
//   static double ceiling(double peak);
//   static QString scale(double ceiling, const QLocale &);
//   static QString tip(const QString &age, const Point &, const QLocale &);
template <class Series>
class LineGraph final : public QWidget
{
    using Point = typename Series::Point;
    using History = HistoryRing<Point>;

public:
    LineGraph(QLabel *scale, const QString &name) : m_scale(scale)
    {
        setObjectName(name);
        // Two spare points close a segment down to the bottom for its fill.
        for (auto &line : m_lines)
            line.reserve(History::Capacity + 2);
        updatePens();
    }

    void sync(const History *history, qint64 end)
    {
        m_history = history;
        m_end = end;
        m_first = 0;
        m_count = 0;
        double peak = 0.;
        if (history) {
            while (m_first < history->size() && (*history)[m_first].timeMs <= end - History::SpanMs)
                ++m_first;
            for (int i = m_first; i < history->size() && (*history)[i].timeMs <= end; ++i) {
                for (int line = 0; line < Series::Lines; ++line)
                    peak = std::max(peak, Series::value((*history)[i], line));
                ++m_count;
            }
        }
        const auto ceiling = Series::ceiling(peak);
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
        // All fills go under all lines, so neither series hides the other's
        // line whichever one is higher. The first series ends up on top.
        const auto flush = [&] {
            painter.setPen(Qt::NoPen);
            for (int line = Series::Lines - 1; line >= 0; --line)
                fill(m_lines[line], m_fills[line]);
            painter.setBrush(Qt::NoBrush);
            for (int line = Series::Lines - 1; line >= 0; --line)
                draw(m_lines[line], m_pens[line]);
            clear();
        };
        clear();
        for (int i = m_first; i < m_first + m_count; ++i) {
            const auto &point = (*m_history)[i];
            const bool gap = Series::value(point, 0) < 0;
            if (point.breakBefore || gap)
                flush();
            if (gap)
                continue;
            const double x = (1. - double(m_end - point.timeMs) / History::SpanMs) * right;
            for (int line = 0; line < Series::Lines; ++line)
                m_lines[line].append(QPointF(x, bottom * (1. - Series::value(point, line) / m_ceiling)));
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
    void clear()
    {
        for (auto &line : m_lines)
            line.clear();
    }

    void refreshScale()
    {
        const auto text = Series::scale(m_ceiling, locale());
        if (m_scale->text() != text)
            m_scale->setText(text);
    }

    QString tooltip(QPoint pos) const
    {
        if (!m_count || width() < 2 || pos.x() < 0 || pos.x() >= width())
            return {};
        constexpr auto span = History::SpanMs;
        const auto time = m_end - span + qRound64(double(pos.x()) * span / (width() - 1));
        const auto *point = nearestHistoryPoint<Point>(m_count,
            [this](qsizetype i) -> const Point & { return (*m_history)[m_first + i]; },
            [](const Point &) { return true; }, m_end, time, span);
        if (!point)
            return {};
        const auto loc = locale();
        return plainTooltip(Series::tip(historyPointAge(m_end, *point, loc), *point, loc));
    }

    void updatePens()
    {
        // Cached, so read the Active group (#344; see seriesColors()).
        m_grid = palette().color(QPalette::Active, QPalette::Mid);
        const auto colors = seriesColors(palette());
        for (int line = 0; line < Series::Lines; ++line) {
            m_pens[line] = QPen(colors[line], 1, line ? Qt::DashLine : Qt::SolidLine);
            m_fills[line] = graphFill(colors[line]);
        }
        update();
    }

    QLabel *m_scale;
    const History *m_history = nullptr;
    qint64 m_end = 0;
    int m_first = 0, m_count = 0;
    double m_ceiling = Series::MinimumScale;
    std::array<QPolygonF, Series::Lines> m_lines;
    QColor m_grid;
    std::array<QBrush, Series::Lines> m_fills;
    std::array<QPen, Series::Lines> m_pens;
    Hover m_hover;
};
}
