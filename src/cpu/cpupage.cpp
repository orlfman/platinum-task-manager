// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cpupage.h"
#include "ui/graphcolors_p.h"
#include "ui/graphhover_p.h"
#include "ui/labeltips_p.h"

#include "ui/temperaturecolors_p.h"

#include <QButtonGroup>
#include <QApplication>
#include <QBrush>
#include <QEvent>
#include <QFontDatabase>
#include <QGlyphRun>
#include <QGridLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QScrollBar>
#include <QAbstractScrollArea>
#include <QAccessibleWidget>
#include <QStackedWidget>
#include <QStyle>
#include <QStaticText>
#include <QTextLayout>
#include <QToolTip>

#include <algorithm>
#include <bitset>
#include <cmath>
#include <tuple>

namespace About
{
namespace
{
using namespace Qt::StringLiterals;
constexpr int ColumnCap = 32;
constexpr qint64 SpanMs = CpuHistory::SpanMs;
const QString dash = u"—"_s;
QString number(double v, int precision, const QLocale &locale) { return locale.toString(v, 'f', precision); }
QString value(std::optional<double> v, int precision, const QString &unit, const QLocale &locale)
{
    return v ? number(*v, precision, locale) + unit : dash;
}
QString mhz(double v, const QLocale &locale) { return locale.toString(qRound64(v)) + u" MHz"_s; }
QString ghz(double v, int digits, const QLocale &locale) { return number(v / 1000, digits, locale) + u" GHz"_s; }
QFont smallFont() { return QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont); }
struct ColumnMetrics {
    int units, cell, normalHeight, smallHeight;
    ColumnMetrics(const QFont &normal, const QFont &small, int maxCpu, const QLocale &locale)
    {
        QFontMetrics fm(normal), sm(small);
        units = sm.horizontalAdvance(u"GHz"_s) + 4;
        int digit = 0;
        for (int i = 0; i < 10; ++i)
            digit = std::max(digit, sm.horizontalAdvance(locale.toString(i)));
        const QString sampleId = locale.toString(std::max(0, maxCpu)) + u'•';
        cell
            = std::max({ 3 * digit, sm.horizontalAdvance(number(9.9, 1, locale)), fm.horizontalAdvance(sampleId) }) + 2;
        normalHeight = fm.height();
        smallHeight = sm.height();
    }
};
QString temperatureStateText(CpuTemperatureState state)
{
    using State = CpuTemperatureState;
    if (state == State::High)
        return QCoreApplication::translate("CpuTemperature", "high");
    if (state == State::Critical)
        return QCoreApplication::translate("CpuTemperature", "critical");
    return {};
}

QString temperatureLimitsText(const CpuTemperatureLimits &limits, const QLocale &locale, bool inlineLimits = false)
{
    const auto high = locale.toString(limits.highCelsius);
    const auto critical = locale.toString(limits.criticalCelsius);
    using Source = CpuTemperatureLimitSource;
    switch (limits.source) {
    case Source::Chip:
        return (inlineLimits ? QCoreApplication::translate("CpuTemperature", "high %1 °C, critical %2 °C")
                             : QCoreApplication::translate("CpuTemperature", "High %1 °C · critical %2 °C")).arg(high, critical);
    case Source::Derived:
        return (inlineLimits ? QCoreApplication::translate("CpuTemperature", "high %1 °C (derived), critical %2 °C")
                             : QCoreApplication::translate("CpuTemperature", "High %1 °C (derived) · critical %2 °C")).arg(high, critical);
    case Source::Default:
        return QCoreApplication::translate("CpuTemperature", "Limits not reported by this processor; using %1 °C and %2 °C")
            .arg(high, critical);
    }
    return {};
}

QString temperatureLine(QString line, CpuTemperatureState state, const QString &limits = {})
{
    const auto severity = temperatureStateText(state);
    if (severity.isEmpty() && limits.isEmpty())
        return line;
    if (severity.isEmpty() || limits.isEmpty())
        return QCoreApplication::translate("CpuTemperature", "%1 (%2)").arg(line, severity + limits);
    return QCoreApplication::translate("CpuTemperature", "%1 (%2; %3)").arg(line, severity, limits);
}

class InfoLabel final : public QLabel
{
public:
    using QLabel::QLabel;
    std::function<QString()> tip;
    Hover hover;
    QString full;
    bool elide = false;
    QSize minimumSizeHint() const override
    {
        QSize hint = QLabel::minimumSizeHint();
        // The stack can shrink Details to the label's single-line minimum.
        // Reserve all wrapped lines of a Power error at the current width.
        if (wordWrap())
            hint.setHeight(heightForWidth(width()));
        return hint;
    }
    void sync(const QString &s)
    {
        if (full == s && !text().isEmpty())
            return;
        full = s;
        setText(s);
        if (elide)
            cacheName();
    }

private:
    QStaticText name, ellipsis;
    QList<qreal> boundaries;
    qreal natural = 0, dots = 0, cut = 0;
    void cacheName()
    {
        name.setTextFormat(Qt::PlainText);
        name.setText(full);
        ellipsis.setText(u"…"_s);
        name.prepare(QTransform(), font());
        ellipsis.prepare(QTransform(), font());
        dots = ellipsis.size().width();
        QTextLayout layout(full, font());
        layout.beginLayout();
        auto line = layout.createLine();
        layout.endLayout();
        boundaries.clear();
        natural = line.isValid() ? line.naturalTextWidth() : 0;
        if (line.isValid()) {
            for (int i = 0; i < full.size(); i = layout.nextCursorPosition(i))
                boundaries.append(line.cursorToX(i));
            std::sort(boundaries.begin(), boundaries.end());
        }
        fit();
    }
    void fit()
    {
        const auto it = std::upper_bound(boundaries.cbegin(), boundaries.cend(), width() - dots);
        cut = it == boundaries.cbegin() ? 0 : *(it - 1);
    }

protected:
    void changeEvent(QEvent *e) override
    {
        QLabel::changeEvent(e);
        if (elide && e->type() == QEvent::FontChange)
            cacheName();
    }
    void resizeEvent(QResizeEvent *e) override
    {
        QLabel::resizeEvent(e);
        if (elide)
            fit();
        if (wordWrap() && e->size().width() != e->oldSize().width()
            && (e->oldSize().width() < 0 || heightForWidth(width()) != heightForWidth(e->oldSize().width())))
            updateGeometry();
    }
    void paintEvent(QPaintEvent *e) override
    {
        if (!elide) {
            QLabel::paintEvent(e);
            return;
        }
        QPainter p(this);
        p.setPen(palette().color(QPalette::WindowText));
        const qreal y = (height() - name.size().height()) / 2;
        if (natural <= width())
            p.drawStaticText(QPointF(width() - natural, y), name);
        else {
            const qreal x = std::max(0., width() - cut - dots);
            p.save();
            p.setClipRect(QRectF(x, 0, cut, height()));
            p.drawStaticText(QPointF(x, y), name);
            p.restore();
            p.drawStaticText(QPointF(x + cut, y), ellipsis);
        }
    }
    bool event(QEvent *e) override
    {
        if (tip && hover.handle(this, e, [this](QPoint) { return tip(); }, [this] { return labelTextArea(this); }))
            return true;
        return QLabel::event(e);
    }
};
class CpuGraph final : public QWidget
{
    const CpuPageView &v;
    const CpuHistory *liveHistory;
    QPolygonF poly;
    Hover hover;
    QColor pFill, eFill, outline;
    qint64 end = 0;
    double x(qint64 t) const { return (1.0 - double(end - t) / SpanMs) * (width() - 1); }
    double y(double share) const { return (1 - std::clamp(share, 0., 100.) / 100) * (height() - 1); }
    void colors()
    {
        pFill = palette().color(QPalette::Active, QPalette::Highlight);
        eFill = secondaryGraphColor(pFill);
        pFill.setAlpha(158);
        eFill.setAlpha(158);
        outline = palette().color(QPalette::Text);
        outline.setAlpha(122);
    }
    qsizetype pointCount() const { return liveHistory ? liveHistory->size() : v.history.size(); }
    const CpuPoint &point(qsizetype i) const { return liveHistory ? (*liveHistory)[i] : v.history[i]; }
    QString tip(QPoint pos) const;

public:
    explicit CpuGraph(const CpuPageView &view, const CpuHistory *history)
        : v(view)
        , liveHistory(history)
    {
        setObjectName(u"cpuGraph"_s);
        poly.reserve(2 * CpuHistory::Capacity + 2);
        colors();
    }
    void sync();
    void retranslate() { setAccessibleName(tr("CPU usage over 2 minutes")); }
    void useHistory(const CpuHistory *history) { liveHistory = history; }

protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::PaletteChange)
            colors();
        if (hover.handle(this, e, [this](QPoint pos) { return tip(pos); }))
            return true;
        return QWidget::event(e);
    }
};
QString CpuGraph::tip(QPoint pos) const
{
    if (width() < 2 || pos.x() < 0 || pos.x() >= width())
        return {};
    const qint64 t = end - SpanMs + qRound64(double(pos.x()) * SpanMs / (width() - 1));
    const auto *nearest = nearestHistoryPoint<CpuPoint>(pointCount(), [this](qsizetype i) -> const CpuPoint & { return point(i); },
        [](const CpuPoint &pt) { return pt.p.has_value(); }, end, t, SpanMs);
    if (!nearest)
        return {};
    const auto loc = locale();
    const double e = nearest->e.value_or(0.);
    const auto age = historyPointAge(end, *nearest, loc);
    QString text = tr("%1 s ago: %2%").arg(age, number(*nearest->p + e, 1, loc));
    if (nearest->e)
        text += tr(" (P-cores %1%, E-cores %2%)").arg(number(*nearest->p, 1, loc), number(e, 1, loc));
    return text;
}
void CpuGraph::sync()
{
    const auto count = pointCount();
    poly.reserve(2 * count + 2);
    end = v.endTimeMs.value_or(count == 0 ? 0 : point(count - 1).timeMs);
    std::optional<double> low, high;
    const CpuPoint *last = nullptr;
    for (qsizetype i = 0; i < count; ++i) {
        const auto &pt = point(i);
        if (pt.timeMs > end || end - pt.timeMs >= SpanMs)
            continue;
        last = &pt;
        if (!pt.p)
            continue;
        double total = *pt.p + pt.e.value_or(0.);
        low = std::min(low.value_or(total), total);
        high = std::max(high.value_or(total), total);
    }
    const auto loc = locale();
    QString description = tr("Current %1").arg(value(v.usage, 1, u"%"_s, loc));
    if (v.usage && last && last->p && last->e)
        description += tr(", P-cores %1%, E-cores %2%").arg(number(*last->p, 1, loc), number(*last->e, 1, loc));
    description += tr(", minimum %1, maximum %2").arg(value(low, 1, u"%"_s, loc), value(high, 1, u"%"_s, loc));
    if (accessibleDescription() != description)
        setAccessibleDescription(description);
    hover.refresh(this);
    if (isVisible())
        update();
}
void CpuGraph::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::Mid));
    for (int percent : { 25, 50, 75 })
        painter.drawLine(0, qRound(y(percent)), width() - 1, qRound(y(percent)));
    const auto count = pointCount();
    for (qsizetype i = 0; i < count;) {
        const auto &first = point(i);
        if (!first.p || first.timeMs <= end - SpanMs || first.timeMs > end) {
            ++i;
            continue;
        }
        qsizetype begin = i++;
        const bool split = first.e.has_value();
        while (i < count && point(i).p && point(i).e.has_value() == split
               && !point(i).breakBefore && point(i).timeMs <= end)
            ++i;
        auto edge = [&](qsizetype j, bool total) {
            const auto &pt = point(j);
            return QPointF(x(pt.timeMs), y(*pt.p + (total ? pt.e.value_or(0.) : 0.)));
        };
        poly.resize(0);
        for (auto j = begin; j < i; ++j)
            poly.append(edge(j, false));
        poly.append(QPointF(poly.last().x(), height() - 1));
        poly.append(QPointF(poly.first().x(), height() - 1));
        painter.setPen(Qt::NoPen);
        painter.setBrush(pFill);
        painter.drawPolygon(poly);
        poly.resize(0);
        for (auto j = begin; j < i; ++j)
            poly.append(edge(j, true));
        if (split) {
            for (auto j = i; j > begin;)
                poly.append(edge(--j, false));
            painter.setBrush(eFill);
            painter.drawPolygon(poly);
            poly.resize(i - begin);
        }
        painter.setPen(outline);
        painter.setBrush(Qt::NoBrush);
        if (poly.size() == 1)
            painter.drawPoint(poly.first());
        else
            painter.drawPolyline(poly);
    }
    if (v.pCapacity) {
        painter.setPen(QPen(palette().color(QPalette::Text), 1, Qt::DashLine));
        int row = qRound(y(100 * *v.pCapacity));
        painter.drawLine(0, row, width() - 1, row);
    }
}
struct CoreText {
    QList<QGlyphRun> runs;
    int width = 0, height = 0;

    CoreText(const QString &label, const QFont &font, QWidget *device)
    {
        QTextLayout layout(label, font, device);
        QTextOption options;
        options.setTextDirection(device->layoutDirection());
        layout.setTextOption(options);
        layout.setCacheEnabled(true);
        layout.beginLayout();
        const auto line = layout.createLine();
        layout.endLayout();
        if (!line.isValid())
            return;
        runs = layout.glyphRuns(0, -1, QTextLayout::RetrieveGlyphIndexes | QTextLayout::RetrieveGlyphPositions);
        // Formatted drawText centers the unrounded line extents in 26.6
        // coordinates. Rounded font metrics shift glyphs at fractional DPR.
        width = qRound(line.naturalTextWidth() * 64);
        height = qRound((line.ascent() + line.descent()) * 64);
    }

    void draw(QPainter &p, const QRect &rect, Qt::Alignment horizontal = Qt::AlignHCenter) const
    {
        const int dx = rect.width() * 64 - width;
        const int dy = rect.height() * 64 - height;
        const int x = horizontal.testFlag(Qt::AlignHCenter) ? dx / 2 : horizontal.testFlag(Qt::AlignRight) ? dx : 0;
        const QPointF origin(rect.x() + x / 64., rect.y() + (dy / 2) / 64.);
        const bool clip = dx < 0 || dy < 0;
        if (clip)
            p.setClipRect(rect);
        for (const auto &run : runs)
            p.drawGlyphRun(origin, run);
        if (clip)
            p.setClipping(false);
    }
};

struct CoreTextCache {
    QHash<QString, int> ids;
    QList<CoreText> entries;

    int prepare(const QString &label, const QFont &font, QWidget *device)
    {
        const auto found = ids.constFind(label);
        if (found != ids.cend())
            return *found;
        const int index = int(entries.size());
        entries.emplaceBack(label, font, device);
        ids.insert(label, index);
        return index;
    }

    void clear()
    {
        ids.clear();
        entries.clear();
    }
};

class CpuCoresView final : public QAbstractScrollArea
{
    Q_OBJECT
    Q_PROPERTY(bool numberRowsVisible READ numberRowsVisible)
    Q_PROPERTY(int columnsPerRow READ columnsPerRow)
    Q_PROPERTY(int barHeight READ currentBarHeight)
    QStringList titles;
    const QStringList units = { u"GHz"_s, u"°C"_s };
    struct Cell {
        CpuColumn data;
        QString id, usage, clock, temp;
        std::optional<int> temperatureOwner;
        int idText = 0, usageText = 0, clockText = 0, tempText = 0;
        qsizetype source = 0, groupEnd = 0, onlineSibling = -1;
    };
    QList<Cell> cells;
    QFont small = smallFont();
    CoreTextCache normalText, smallText;
    std::array<int, 3> titleText {};
    std::array<int, 2> unitText {};
    int dashText = 0;
    int maxCpuId = 31;
    ColumnMetrics metrics { font(), small, maxCpuId, locale() };
    bool textDirty = true;
    QBrush track, pFill, eFill;
    QPen text, muted, divider, pUsage, eUsage;
    std::array<std::array<QPen, 2>, QPalette::NColorGroups> temperaturePens;
    Hover hover;
    int columns = 1, rowHeight = 1, barHeight = 1;
    bool numbers = true;
    bool hasCoreTemperatureSensors = true;
    int scrollWidth = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    static constexpr int Gap = 6;
    static constexpr int UsagePadding = 2;
    int yAt(int i) const { return (i / columns) * rowHeight - verticalScrollBar()->value(); }
    std::array<int, ColumnCap + 1> edges { };
    int xAt(int col) const { return edges[col]; }
    void updateColors();
    void updateTemperaturePens();
    void prepareText();
    void refreshText();
    void geometry();
    QString tip(QPoint pos) const;
    int cellAt(QPoint pos) const;

public:
    QString accessibleValues() const
    {
        QStringList rows;
        rows.reserve(cells.size());
        for (const auto &cell : cells) {
            const auto &cpu = cell.data;
            QString row = tr("CPU %1").arg(locale().toString(cpu.cpu));
            if (cpu.favored)
                row += tr(", favored");
            if (cpu.online == true) {
                row += tr(", usage %1, clock %2")
                           .arg(value(cpu.usage, 1, u"%"_s, locale()), cpu.clockMHz ? mhz(*cpu.clockMHz, locale()) : dash);
            } else {
                row += cpu.online ? tr(", offline") : tr(", online state unavailable");
            }
            if (hasCoreTemperatureSensors && (cpu.online == true || cpu.temperature)) {
                row += tr(", temperature %1").arg(value(cpu.temperature, 0, u" °C"_s, locale()));
                if (cpu.temperatureState != CpuTemperatureState::Normal && cpu.temperature)
                    row += tr(", %1").arg(temperatureStateText(cpu.temperatureState));
            }
            if (cell.temperatureOwner)
                row += tr(", shared with CPU %1").arg(locale().toString(*cell.temperatureOwner));
            rows.append(row);
        }
        return rows.join(u'\n');
    }
    bool numberRowsVisible() const { return numbers; }
    int columnsPerRow() const { return columns; }
    int currentBarHeight() const { return barHeight; }
    static int minimumRowHeight(int normalHeight, int smallHeight, bool wrapped, int numberRows = 2)
    {
        const int minBar = wrapped ? 2 * normalHeight : 10;
        // Even the tallest fill that needs its label above leaves a full line above it.
        const int usageRoom = 2 * smallHeight + UsagePadding - 1;
        return 2 * normalHeight + numberRows * smallHeight + std::max(minBar, usageRoom) + 2;
    }
    CpuCoresView()
    {
        setObjectName(u"cpuCores"_s);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        updateColors();
        updateTemperaturePens();
    }
    void updateAccessibleName()
    {
        setAccessibleName(hasCoreTemperatureSensors ? tr("Per core CPU usage, clock and temperature")
                                                    : tr("Per core CPU usage and clock"));
    }
    void retranslate()
    {
        updateAccessibleName();
        titles = { tr("CPUs"), tr("P-cores"), tr("E-cores") };
        textDirty = true;
    }
    void sync(const CpuPageView &view);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *e) override
    {
        QAbstractScrollArea::resizeEvent(e);
        geometry();
    }
    void changeEvent(QEvent *e) override
    {
        if (e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange || e->type() == QEvent::LocaleChange) {
            if (e->type() == QEvent::LocaleChange)
                textDirty = true;
            small = smallFont();
            metrics = ColumnMetrics(font(), small, maxCpuId, locale());
            geometry();
            refreshText();
        }
        if (e->type() == QEvent::StyleChange) {
            scrollWidth = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
            geometry();
        }
        if (e->type() == QEvent::PaletteChange)
            updateColors();
        if (e->type() == QEvent::LayoutDirectionChange)
            refreshText();
        QAbstractScrollArea::changeEvent(e);
    }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::DevicePixelRatioChange)
            refreshText();
        return QAbstractScrollArea::event(e);
    }
    bool viewportEvent(QEvent *e) override
    {
        if (e->type() == QEvent::PaletteChange)
            updateTemperaturePens();
        if (e->type() == QEvent::DevicePixelRatioChange)
            refreshText();
        if (hover.handle(viewport(), e, [this](QPoint pos) { return tip(pos); }))
            return true;
        return QAbstractScrollArea::viewportEvent(e);
    }
    void scrollContentsBy(int, int) override { viewport()->update(); }
};
QColor contrastingUsageText(const QPalette &palette, QColor fillColor)
{
    // Measure contrast in linear sRGB so a saturated hue does not look
    // brighter than it is. Text and Base supply both sides of the palette.
    const double fill = relativeLuminance(fillColor);
    QColor best;
    double bestRatio = 0;
    for (const auto role : { QPalette::HighlightedText, QPalette::Text, QPalette::Base }) {
        const QColor color = palette.color(QPalette::Active, role);
        const double ratio = contrastRatio(relativeLuminance(color), fill);
        if (ratio > bestRatio) {
            bestRatio = ratio;
            best = color;
        }
    }
    return best;
}
void CpuCoresView::updateColors()
{
    const auto &pal = palette();
    const QColor pColor = pal.color(QPalette::Active, QPalette::Highlight);
    const QColor eColor = secondaryGraphColor(pColor);
    track = pal.color(QPalette::AlternateBase);
    pFill = pColor;
    eFill = eColor;
    text = pal.color(QPalette::Text);
    muted = pal.color(QPalette::PlaceholderText);
    divider = pal.color(QPalette::Mid);
    pUsage = contrastingUsageText(pal, pColor);
    eUsage = contrastingUsageText(pal, eColor);
}
void CpuCoresView::updateTemperaturePens()
{
    const auto colors = temperatureColors(viewport()->palette(), KColorScheme::View, QPalette::Text, QPalette::Base);
    for (const auto group : temperatureGroups)
        temperaturePens[group] = {QPen(colors[group][0]), QPen(colors[group][1])};
}
void CpuCoresView::prepareText()
{
    auto *device = viewport();
    const QFont normalFont(font(), device);
    const QFont numberFont(small.resolve(font()), device);
    for (size_t i = 0; i < titleText.size(); ++i)
        titleText[i] = normalText.prepare(titles.at(i), normalFont, device);
    dashText = normalText.prepare(dash, normalFont, device);
    unitText[0] = smallText.prepare(units.at(0), numberFont, device);
    if (hasCoreTemperatureSensors)
        unitText[1] = smallText.prepare(units.at(1), numberFont, device);
    const auto loc = locale();
    for (auto &cell : cells) {
        cell.id = loc.toString(cell.data.cpu);
        if (cell.data.favored)
            cell.id += u'•';
        cell.idText = normalText.prepare(cell.id, normalFont, device);
        cell.usageText = smallText.prepare(cell.usage, numberFont, device);
        cell.clockText = smallText.prepare(cell.clock, numberFont, device);
        if (hasCoreTemperatureSensors)
            cell.tempText = smallText.prepare(cell.temp, numberFont, device);
    }
}
void CpuCoresView::refreshText()
{
    normalText.clear();
    smallText.clear();
    if (!titles.isEmpty())
        prepareText();
    viewport()->update();
}
void CpuCoresView::sync(const CpuPageView &view)
{
    const auto &cpus = view.cpus;
    const auto sameTopology = [&] {
        if (cells.size() != cpus.size())
            return false;
        return std::ranges::all_of(std::as_const(cells), [&](const Cell &cell) {
            return cell.data.topologyKey() == cpus.at(cell.source).topologyKey();
        });
    };
    const bool rebuild = !sameTopology();
    const bool coreSensors = view.hasCoreTemperatureSensors.value_or(true);
    const bool sensorsChanged = std::exchange(hasCoreTemperatureSensors, coreSensors) != coreSensors;
    const bool reformat = textDirty || sensorsChanged;
    const int hovered = hover.owns(viewport()) ? cellAt(hover.position()) : -1;
    bool tipChanged = rebuild || reformat;
    bool geometryChanged = sensorsChanged || cells.size() != cpus.size();
    if (sensorsChanged)
        updateAccessibleName();
    if (rebuild) {
        cells.clear();
        cells.reserve(cpus.size());
        int highestCpu = 0;
        for (qsizetype i = 0; i < cpus.size(); ++i) {
            Cell cell;
            cell.data = cpus[i];
            cell.source = i;
            highestCpu = std::max(highestCpu, cell.data.cpu);
            cells.append(std::move(cell));
        }
        const auto key = [](const Cell &cell) {
            const auto &c = cell.data;
            const bool known = c.siblingLeader || (c.package && c.core);
            return std::tuple(!known, known ? c.type : CpuType::Plain, known ? c.package : std::nullopt,
                              known && !c.siblingLeader,
                              known ? c.siblingLeader.value_or(c.core.value_or(c.cpu)) : c.cpu, c.sibling, c.cpu);
        };
        const auto sameCore = [](const CpuColumn &a, const CpuColumn &b) {
            if (a.type != b.type || a.package != b.package)
                return false;
            if (a.siblingLeader || b.siblingLeader)
                return a.siblingLeader && a.siblingLeader == b.siblingLeader;
            return a.package && a.core && a.core == b.core;
        };
        std::ranges::sort(cells, {}, key);
        for (qsizetype start = 0; start < cells.size();) {
            qsizetype end = start + 1;
            while (end < cells.size() && sameCore(cells.at(start).data, cells.at(end).data))
                ++end;
            cells[start].groupEnd = end;
            start = end;
        }
        if (!cells.isEmpty() && highestCpu != maxCpuId) {
            maxCpuId = highestCpu;
            metrics = ColumnMetrics(font(), small, maxCpuId, locale());
            geometryChanged = true;
        }
    }
    if (geometryChanged)
        geometry();
    const auto loc = locale();
    auto *device = viewport();
    const QFont numberFont(small.resolve(font()), device);
    const bool allText = rebuild || reformat
        || normalText.entries.size() > std::max<qsizetype>(64, 2 * cells.size())
        || smallText.entries.size() > std::max<qsizetype>(128, 4 * cells.size());
    for (qsizetype start = 0; start < cells.size();) {
        const auto end = cells.at(start).groupEnd;
        auto &leader = cells[start];
        if (end > start + 1) {
            bool onlineChanged = rebuild;
            for (auto i = start; i < end && !onlineChanged; ++i)
                onlineChanged = cells.at(i).data.online != cpus.at(cells.at(i).source).online;
            if (onlineChanged) {
                leader.onlineSibling = -1;
                for (auto i = start; i < end; ++i) {
                    if (cpus.at(cells.at(i).source).online == true) {
                        leader.onlineSibling = i;
                        break;
                    }
                }
            }
        }
        const auto owner = leader.onlineSibling;
        const auto *sensor = owner >= 0 ? &cpus.at(cells.at(owner).source) : nullptr;
        const bool shares = hasCoreTemperatureSensors && sensor && sensor->temperatureReason != CpuCoreTemperatureReason::NotSampled;
        for (auto i = start; i < end; ++i) {
            auto &cell = cells[i];
            auto cpu = cpus.at(cell.source);
            std::optional<int> temperatureOwner;
            if (shares && i != owner) {
                temperatureOwner = sensor->cpu;
                cpu.temperature = sensor->temperature;
                cpu.temperatureReason = sensor->temperatureReason;
                cpu.temperatureState = sensor->temperatureState;
            }
            const bool online = cpu.online == true;
            const bool onlineChanged = cpu.online != cell.data.online;
            const auto set = [&](QString &text, int &index, QString value) {
                if (text == value && !allText)
                    return;
                text = std::move(value);
                if (!allText)
                    index = smallText.prepare(text, numberFont, device);
            };
            if (allText || onlineChanged || cpu.usage != cell.data.usage)
                set(cell.usage, cell.usageText, online ? value(cpu.usage, 0, {}, loc) : dash);
            if (allText || onlineChanged || cpu.clockMHz != cell.data.clockMHz)
                set(cell.clock, cell.clockText, online && cpu.clockMHz ? number(*cpu.clockMHz / 1000., 1, loc) : dash);
            if (hasCoreTemperatureSensors && (allText || onlineChanged || cpu.temperature != cell.data.temperature
                                               || temperatureOwner != cell.temperatureOwner)) {
                set(cell.temp, cell.tempText, temperatureOwner ? u"–"_s : online ? value(cpu.temperature, 0, {}, loc) : dash);
            }
            if (i == hovered && (cpu != cell.data || temperatureOwner != cell.temperatureOwner))
                tipChanged = true;
            cell.data = cpu;
            cell.temperatureOwner = temperatureOwner;
        }
        start = end;
    }
    if (allText) {
        textDirty = false;
        refreshText();
    }
    if (tipChanged)
        hover.refresh(device);
    if (isVisible())
        device->update();
}
void CpuCoresView::geometry()
{
    // Decide whether the full viewport needs a scrollbar before sizing its
    // columns. Using the current viewport for this decision can alternate
    // between adding a bar and hiding the number rows on every layout.
    const QSize full = maximumViewportSize();
    const int available = std::max(1, full.width() - metrics.units - Gap);
    auto fit = [&](int pixels) {
        columns = std::clamp(std::min({ int(cells.size()), ColumnCap, pixels / 6 }), 1, ColumnCap);
        numbers = pixels / columns >= metrics.cell;
    };
    auto rowCount = [&] { return std::max(1, (int(cells.size()) + columns - 1) / columns); };
    const int numberRows = hasCoreTemperatureSensors ? 2 : 1;
    auto labelHeight = [&] { return 2 * metrics.normalHeight + (numbers ? numberRows * metrics.smallHeight : 0); };
    auto minRowHeight = [&] {
        return minimumRowHeight(metrics.normalHeight, numbers ? metrics.smallHeight : 0, rowCount() > 1, numberRows);
    };
    fit(available);
    if (rowCount() * minRowHeight() > full.height())
        fit(std::max(1, available - scrollWidth));
    const int actualWidth = std::max(1, viewport()->width() - metrics.units - Gap);
    for (int i = 0; i <= columns; ++i)
        edges[i] = metrics.units + Gap + actualWidth * i / columns;
    const int rows = rowCount();
    const int labels = labelHeight();
    rowHeight = std::max(minRowHeight(), viewport()->height() / rows);
    barHeight = rowHeight - labels - 2;
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(0, std::max(0, rows * rowHeight - viewport()->height()));
}
int CpuCoresView::cellAt(QPoint pos) const
{
    const int origin = xAt(0), extent = viewport()->width() - origin;
    if (pos.x() < origin || extent <= 0)
        return -1;
    const int col = ((pos.x() - origin + 1) * columns - 1) / extent;
    if (col < 0 || col >= columns)
        return -1;
    const int i = (pos.y() + verticalScrollBar()->value()) / rowHeight * columns + col;
    return i >= 0 && i < cells.size() ? i : -1;
}
QString CpuCoresView::tip(QPoint pos) const
{
    const int i = cellAt(pos);
    if (i < 0)
        return {};
    const int col = i % columns;
    const auto loc = locale();
    const auto &cell = cells[i];
    const auto &d = cell.data;
    if (d.favored) {
        const int right = (xAt(col) + xAt(col + 1) + fontMetrics().horizontalAdvance(cells[i].id)) / 2;
        const QRect dot(right - fontMetrics().horizontalAdvance(u'•'), yAt(i) + metrics.normalHeight + barHeight,
                        fontMetrics().horizontalAdvance(u'•'), metrics.normalHeight);
        if (dot.contains(pos))
            return tr("favored core: the scheduler prefers it for the busiest threads");
    }
    QString text = tr("CPU %1").arg(loc.toString(d.cpu));
    if (d.type != CpuType::Plain)
        text += d.type == CpuType::Performance ? tr(" · P-core") : tr(" · E-core");
    if (d.favored)
        text += tr(" · favored");
    if (d.online == true) {
        text += tr("\nUsage: %1").arg(value(d.usage, 1, u"%"_s, loc));
        // Before the first regular sample there is no clock yet, not a missing one (#75).
        text += tr("\nClock: %1").arg(d.clockMHz ? mhz(*d.clockMHz, loc)
                                                 : d.noClock ? tr("unavailable (no clock reading)") : dash);
        if (d.maxMHz)
            text += tr(" (max %1)").arg(mhz(*d.maxMHz, loc));
        switch (d.clockNote) {
        case CpuClockNote::Precise: text += tr("\nAverage while busy over the last interval (APERF/MPERF)"); break;
        case CpuClockNote::TooIdle: text += tr("\nToo idle for an interval clock"); break;
        case CpuClockNote::Restarting:
        case CpuClockNote::Failed: text += tr("\nPrecise clock unavailable this interval"); break;
        case CpuClockNote::Sysfs: break;
        }
    } else {
        text += d.online ? tr("\nOffline") : tr("\nOnline state unavailable");
        if (!cell.temperatureOwner)
            return text;
    }
    if (!hasCoreTemperatureSensors)
        return text;
    if (d.temperature) {
        text += tr("\nTemperature: %1").arg(value(d.temperature, 0, u" °C"_s, loc));
        const auto severity = temperatureStateText(d.temperatureState);
        if (d.package && d.core) {
            if (severity.isEmpty())
                text += tr(" (package %1, core %2)").arg(loc.toString(*d.package), loc.toString(*d.core));
            else
                text += tr(" (%1; package %2, core %3)").arg(severity, loc.toString(*d.package), loc.toString(*d.core));
        } else if (!severity.isEmpty()) {
            text += tr(" (%1)").arg(severity);
        }
    } else {
        switch (d.temperatureReason) {
        case CpuCoreTemperatureReason::NoCoreSensor: text += tr("\nTemperature: unavailable (no sensor for this core)"); break;
        case CpuCoreTemperatureReason::ReadFailed: text += tr("\nTemperature: unavailable (read failed)"); break;
        default: text += tr("\nTemperature: %1").arg(dash); break;
        }
    }
    if (cell.temperatureOwner)
        text += tr("\nTemperature shared with CPU %1").arg(loc.toString(*cell.temperatureOwner));
    return text;
}
void CpuCoresView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    if (cells.isEmpty()) {
        normalText.entries.at(dashText).draw(p, viewport()->rect());
        return;
    }
    const int nh = metrics.normalHeight, sh = metrics.smallHeight;
    const int offset = verticalScrollBar()->value(), visibleHeight = viewport()->height();
    const auto titleAlignment = QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft);
    const auto &warningPens = temperaturePens[palette().currentColorGroup()];
    for (int first = offset / rowHeight * columns; first < cells.size(); first += columns) {
        const int y = first / columns * rowHeight - offset;
        if (y >= visibleHeight)
            break;
        const int count = std::min(columns, int(cells.size()) - first);
        const int barY = y + nh, bottom = barY + barHeight;
        std::array<int, ColumnCap> fills;
        for (int col = 0; col < count; ++col) {
            const auto &c = cells.at(first + col);
            const int x = xAt(col), w = xAt(col + 1) - x;
            if (!col || cells.at(first + col - 1).data.type != c.data.type) {
                int endCol = col + 1;
                while (endCol < count && cells.at(first + endCol).data.type == c.data.type)
                    ++endCol;
                if (col) {
                    p.setPen(divider);
                    p.drawLine(x, y, x, y + rowHeight - 1);
                }
                const int titleX = x + (col ? 4 : 0);
                const int titleW = std::max(0, xAt(endCol) - titleX);
                p.setPen(text);
                normalText.entries.at(titleText.at(static_cast<int>(c.data.type)))
                    .draw(p, QRect(titleX, y, titleW, nh), titleAlignment);
            }

            const QRect bar(x + 2, barY, std::max(1, w - 3), barHeight);
            const bool measured = c.data.online == true && c.data.usage.has_value();
            const int filled = measured ? qRound(barHeight * std::clamp(*c.data.usage, 0., 100.) / 100) : 0;
            fills[col] = filled;
            p.fillRect(bar, track);
            if (filled)
                p.fillRect(QRect(bar.left(), bottom - filled, bar.width(), filled),
                    c.data.type == CpuType::Efficiency ? eFill : pFill);

            p.setPen(c.data.online == true ? text : muted);
            normalText.entries.at(c.idText).draw(p, QRect(x, bottom, w, nh));
        }
        if (!numbers)
            continue;

        const int clockY = bottom + nh;
        p.setPen(text);
        smallText.entries.at(unitText[0]).draw(p, QRect(0, clockY, metrics.units, sh));
        if (hasCoreTemperatureSensors)
            smallText.entries.at(unitText[1]).draw(p, QRect(0, clockY + sh, metrics.units, sh));
        for (int col = 0; col < count; ++col) {
            const auto &c = cells.at(first + col);
            const int x = xAt(col), w = xAt(col + 1) - x;
            const bool online = c.data.online == true;
            p.setPen(online ? text : muted);
            smallText.entries.at(c.clockText).draw(p, QRect(x, clockY, w, sh));
            if (hasCoreTemperatureSensors) {
                const auto state = c.data.temperatureState;
                if (state != CpuTemperatureState::Normal && online && c.data.temperature && !c.temperatureOwner)
                    p.setPen(warningPens[static_cast<size_t>(state) - 1]);
                smallText.entries.at(c.tempText).draw(p, QRect(x, clockY + sh, w, sh));
            }

            const int filled = fills[col], fillTop = bottom - filled;
            const bool inside = filled >= sh + UsagePadding;
            const bool measured = online && c.data.usage.has_value();
            p.setPen(inside ? (c.data.type == CpuType::Efficiency ? eUsage : pUsage) : (measured ? text : muted));
            const int usageY = inside ? fillTop + 1 : fillTop - sh;
            smallText.entries.at(c.usageText).draw(p, QRect(x, usageY, w, sh));
        }
    }
}
// The columns are painted in one widget. Expose their named values on a
// screen reader query without formatting a second copy on every sample.
class AccessibleCores final : public QAccessibleWidget
{
public:
    explicit AccessibleCores(CpuCoresView *view)
        : QAccessibleWidget(view)
    {
    }
    QString text(QAccessible::Text type) const override
    {
        if (type == QAccessible::Description)
            return static_cast<CpuCoresView *>(widget())->accessibleValues();
        return QAccessibleWidget::text(type);
    }
};
QAccessibleInterface *accessibleCpuWidget(const QString &name, QObject *object)
{
    if (name == QLatin1StringView(CpuCoresView::staticMetaObject.className()))
        return new AccessibleCores(static_cast<CpuCoresView *>(object));
    return nullptr;
}

QString cpuList(const QList<int> &list, const QLocale &locale)
{
    QStringList ids;
    for (int id : list)
        ids.append(locale.toString(id));
    if (ids.size() == 2 && locale.language() == QLocale::C)
        return QObject::tr("%1 and %2").arg(ids[0], ids[1]);
    return locale.createSeparatedList(ids);
}
} // namespace

QString clockReasonText(ClockStatus status)
{
    using Reason = CpuClockReason;
    switch (status.reason) {
    case Reason::None: return {};
    case Reason::Reference: return QObject::tr("reference clock unknown");
    case Reason::AccessUnknown: return QObject::tr("can't check hardware counter access");
    case Reason::Refused: return QObject::tr("this system refused hardware counters");
    case Reason::Permission: return QObject::tr("needs hardware counter access");
    case Reason::MissingPmu:
    case Reason::Unsupported: return QObject::tr("not supported on this CPU");
    case Reason::Files: return QObject::tr("too many open files");
    case Reason::Offline: return QObject::tr("a CPU went offline");
    case Reason::Open: return QObject::tr("could not open counters (%1)").arg(qt_error_string(status.error));
    case Reason::Starting:
        if (!status.affected)
            return QObject::tr("starting");
        return status.affected == 1 ? QObject::tr("restarting counters on 1 CPU")
                                    : QObject::tr("restarting counters on %1 CPUs").arg(status.affected);
    case Reason::Read: return QObject::tr("counter read failed");
    case Reason::PartialActivity:
        return status.affected == 1 ? QObject::tr("too little activity on 1 busy CPU")
                                    : QObject::tr("too little activity on %1 busy CPUs").arg(status.affected);
    case Reason::LowActivity: return QObject::tr("too little activity for precise clocks");
    }
    return {};
}

namespace
{
enum Detail { Usage, Speed, PSpeed, ESpeed, Temperature, Power, Cores, Threads, Favored, MaxClock, Load, DetailCount };

bool speedTipChanged(const CpuSpeed &a, const CpuSpeed &b)
{
    const auto changedMHz = [](std::optional<double> x, std::optional<double> y) {
        return x.has_value() != y.has_value() || (x && qRound64(*x) != qRound64(*y));
    };
    // Both states show a dash and the same optional clock details.
    const auto tipState = [](CpuSpeedState state) {
        return state == CpuSpeedState::IdleWithoutMeasuredClocks ? CpuSpeedState::NoDelta : state;
    };
    return a.clock != b.clock || a.preciseCpus != b.preciseCpus || a.onlineCpus != b.onlineCpus
        || a.idleCause != b.idleCause || tipState(a.state) != tipState(b.state) || changedMHz(a.mhz, b.mhz) || changedMHz(a.plainMeanMHz, b.plainMeanMHz)
        || a.busiest != b.busiest || a.highest != b.highest
        || (a.state == CpuSpeedState::Partial
            && (a.busyCpus != b.busyCpus || a.missingBusyClocks != b.missingBusyClocks));
}

void updateColumnReadings(QList<CpuColumn> &columns, const MachineInfo *machine,
                          std::span<const CpuReading> readings, bool regular, std::span<const CpuReading> temperatures)
{
    if (!machine)
        return;
    auto entry = machine->cpuTopology.cbegin();
    auto reading = readings.begin();
    auto sensor = temperatures.begin();
    for (auto &column : columns) {
        while (entry != machine->cpuTopology.cend() && entry->cpu < column.cpu)
            ++entry;
        while (reading != readings.end() && reading->cpu < column.cpu)
            ++reading;
        while (sensor != temperatures.end() && sensor->cpu < column.cpu)
            ++sensor;

        const bool haveReading = reading != readings.end() && reading->cpu == column.cpu;
        const bool haveTopology = entry != machine->cpuTopology.cend() && entry->cpu == column.cpu;
        column.online = haveReading ? reading->online : haveTopology ? entry->online : std::nullopt;
        const bool measured = haveReading && regular && column.online == true;
        column.usage = measured ? reading->usagePercent : std::nullopt;
        column.clockMHz = measured ? reading->clockMHz : std::nullopt;
        column.clockNote = measured ? reading->clockNote : CpuClockNote::Sysfs;
        column.noClock = measured && !reading->clockMHz;
        const bool haveSensor = sensor != temperatures.end() && sensor->cpu == column.cpu && column.online == true;
        column.temperature = haveSensor ? sensor->coreCelsius : std::nullopt;
        column.temperatureReason = haveSensor ? sensor->coreTemperatureReason : CpuCoreTemperatureReason::NotSampled;
        column.temperatureState = haveSensor ? sensor->coreTemperatureState : CpuTemperatureState::Normal;
    }
}

CpuPageHardware cpuHardware(const MachineInfo *machine)
{
    CpuPageHardware hardware;
    if (!machine) {
        hardware.reading = true;
        return hardware;
    }
    hardware.processor = machine->cpuModel;
    hardware.cores = machine->cpuCores;
    hardware.threads = machine->cpuThreads;
    hardware.pCores = machine->performanceCores;
    hardware.eCores = machine->efficiencyCores;
    if (machine->favoredCores)
        hardware.favored = machine->favoredCores->cpus;
    const auto limits = [](const CpuClockLimits &clocks) -> CpuPageHardware::ClockLimits {
        const auto mhz = [](std::optional<quint64> kHz) -> std::optional<double> {
            return kHz ? std::optional(double(*kHz) / 1000) : std::nullopt;
        };
        return {mhz(clocks.maxKHz), mhz(clocks.baseKHz)};
    };
    hardware.plainClocks = limits(machine->plainClocks);
    hardware.favoredPClocks = limits(machine->favoredPClocks);
    hardware.otherPClocks = limits(machine->otherPClocks);
    hardware.eClocks = limits(machine->eClocks);
    return hardware;
}

template <class T> void updateOnlineDetails(CpuPageReadings &view, const T &cpus)
{
    for (const auto &cpu : cpus) {
        if (cpu.online == false)
            view.offline.append(cpu.cpu);
        view.onlineUnknown |= !cpu.online.has_value();
    }
}

CpuPageReadings cpuReadings(const CpuSnapshot *sample, bool regular)
{
    CpuPageReadings view;
    if (!sample)
        return view;
    updateOnlineDetails(view, sample->cpus);
    view.load = sample->load;
    for (const auto &pkg : sample->packageTemperatures)
        view.packages.append({pkg.packageId, double(pkg.celsius), pkg.kind, pkg.limits, pkg.state});
    if (sample->temperatureFromCore) {
        view.hottestCore = sample->hottestCoreCelsius;
        view.coreTemperatureFallback = sample->coreTemperatureFallback;
    }
    view.temperatureReason = sample->temperatureReason;
    if (sample->temperatureSensorsKnown) {
        view.hasTemperatureSensors = sample->hasTemperatureSensors;
        view.hasCoreTemperatureSensors = sample->hasCoreTemperatureSensors;
    }
    if (regular) {
        view.speed = sample->speed;
        if (sample->pSpeed)
            view.pSpeed = *sample->pSpeed;
        if (sample->eSpeed)
            view.eSpeed = *sample->eSpeed;
    }
    view.powerPresence = sample->powerPresence();
    if (sample->power) {
        view.powerReason = sample->power->reason;
        if (regular)
            view.watts = sample->power->watts;
    }
    return view;
}

QString temperatureReasonText(CpuTemperatureReason reason)
{
    switch (reason) {
    case CpuTemperatureReason::ReadFailed: return QObject::tr("could not read CPU temperature");
    case CpuTemperatureReason::None: return {};
    }
    return {};
}
}

QList<CpuColumn> cpuColumns(const MachineInfo *machine, std::span<const CpuReading> readings, bool regular,
                           std::span<const CpuReading> temperatures)
{
    QList<CpuColumn> columns;
    if (!machine)
        return columns;
    const auto &topology = machine->cpuTopology;
    columns.reserve(std::max(size_t(topology.size()), readings.size()));
    auto entry = topology.cbegin();
    auto reading = readings.begin();
    while (entry != topology.cend() || reading != readings.end()) {
        CpuColumn column;
        if (entry != topology.cend() && (reading == readings.end() || entry->cpu <= reading->cpu)) {
            column.cpu = entry->cpu;
            if (entry->kind == CpuKind::Performance)
                column.type = CpuType::Performance;
            else if (entry->kind == CpuKind::Efficiency)
                column.type = CpuType::Efficiency;
            column.favored = entry->favored;
            column.package = entry->packageId;
            column.core = entry->coreId;
            column.sibling = entry->siblingIndex;
            column.siblingLeader = entry->siblingLeader;
            if (entry->maxKHz)
                column.maxMHz = double(*entry->maxKHz) / 1000.;
            ++entry;
        } else {
            column.cpu = reading->cpu;
        }
        if (reading != readings.end() && reading->cpu == column.cpu)
            ++reading;
        columns.append(column);
    }
    updateColumnReadings(columns, machine, readings, regular, temperatures);
    return columns;
}

CpuPageView cpuPageView(const MachineInfo *machine, const CpuSnapshot *sample,
                       std::optional<double> usage, std::optional<double> capacity, bool regular,
                       bool includeCores, bool includeCoreTemperatures)
{
    CpuPageView view;
    static_cast<CpuPageHardware &>(view) = cpuHardware(machine);
    if (!machine)
        return view;
    static_cast<CpuPageReadings &>(view) = cpuReadings(sample, regular);
    view.usage = usage;
    view.pCapacity = capacity;
    if (!sample)
        updateOnlineDetails(view, machine->cpuTopology);
    if (includeCores) {
        const auto readings = sample ? std::span<const CpuReading>(sample->cpus) : std::span<const CpuReading>();
        view.cpus = cpuColumns(machine, readings, regular,
                               includeCoreTemperatures ? readings : std::span<const CpuReading>());
    }
    return view;
}

struct CpuPage::Contents {
    CpuPageView v;
    bool preview = false;
    bool pending = true;
    bool staticDirty = true, formatDirty = true;
    bool onlineSampled = false;
    std::optional<bool> hybrid;
    std::bitset<DetailCount> changedValues;
    std::bitset<DetailCount> changedTips;
    const MachineInfo *machine = nullptr, *coreMachine = nullptr;
    QList<int> readingIds;
    QString maxTip, favoredTip;
    QLabel *heading, *graphCaption;
    std::array<QPushButton *, 2> toggles;
    bool appearanceDirty = true;
    TemperatureColors temperatureColors;
    CpuTemperatureState temperatureState = CpuTemperatureState::Normal;
    QFont large;
    bool plotDirty = true, coresDirty = true;
    CpuGraph *graph;
    CpuCoresView *cores;
    QStackedWidget *views;
    QLabel *legendP, *legendE, *legendPMark, *legendEMark;
    InfoLabel *processor;
    QGridLayout *detailsGrid;
    std::array<QLabel *, DetailCount> captions;
    std::array<InfoLabel *, DetailCount> values;
    InfoLabel *loadCaption = nullptr; // captions[Load], with the same tip as its value
};
CpuPage::CpuPage(QWidget *parent, const CpuHistory *history)
    : QWidget(parent)
    , m_liveHistory(history)
    , d(std::make_unique<Contents>())
{
    static const bool accessibilityInstalled = [] {
        QAccessible::installFactory(accessibleCpuWidget);
        return true;
    }();
    Q_UNUSED(accessibilityInstalled);
    d->v.reading = history != nullptr;
    setObjectName(u"cpuPage"_s);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    // Keep the normal gaps, but let them shrink before a third Details
    // row would force the window taller or displace the per-core numbers.
    layout->setSpacing(0);
    const auto addGap = [layout] {
        layout->addSpacerItem(new QSpacerItem(0, 4, QSizePolicy::Minimum, QSizePolicy::Preferred));
    };
    auto *heading = new QHBoxLayout;
    heading->setSpacing(4);
    d->heading = new QLabel;
    heading->addWidget(d->heading);
    d->processor = new InfoLabel;
    d->processor->elide = true;
    d->processor->setTextFormat(Qt::PlainText);
    d->processor->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    d->processor->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    d->processor->tip = [this] { return d->v.processor; };
    heading->addWidget(d->processor, 1);
    layout->addLayout(heading);
    addGap();
    d->views = new QStackedWidget;
    d->views->setMinimumHeight(6 * fontMetrics().lineSpacing());
    auto *total = new QWidget;
    auto *plot = new QVBoxLayout(total);
    plot->setContentsMargins(0, 0, 0, 0);
    plot->setSpacing(0);
    d->graph = new CpuGraph(d->v, history);
    plot->addWidget(d->graph, 1);
    auto *caption = new QHBoxLayout;
    d->graphCaption = new QLabel;
    caption->addWidget(d->graphCaption);
    caption->addStretch();
    d->legendP = new QLabel;
    d->legendE = new QLabel;
    d->legendPMark = new QLabel(u"■"_s);
    d->legendEMark = new QLabel(u"■"_s);
    caption->setSpacing(3);
    for (auto *label : { d->legendPMark, d->legendP, d->legendEMark, d->legendE })
        caption->addWidget(label);
    plot->addLayout(caption);
    d->views->addWidget(total);
    d->cores = new CpuCoresView;
    d->views->addWidget(d->cores);
    layout->addWidget(d->views, 1);
    addGap();
    auto *switches = new QHBoxLayout;
    switches->setSpacing(4);
    auto *group = new QButtonGroup(this);
    for (int i = 0; i < 2; ++i) {
        auto *button = d->toggles[i] = new QPushButton;
        button->setCheckable(true);
        group->addButton(button, i);
        button->setChecked(i == 0);
        switches->addWidget(button);
    }
    switches->addStretch();
    layout->addLayout(switches);
    addGap();
    connect(group, &QButtonGroup::idClicked, d->views, &QStackedWidget::setCurrentIndex);
    connect(d->views, &QStackedWidget::currentChanged, this, [this] {
        if (!d->preview)
            Q_EMIT coreViewChanged(showingLiveCores());
        refreshVisibleGraph();
    });
    auto *details = new QHBoxLayout;
    details->setSpacing(12);
    auto *left = d->detailsGrid = new QGridLayout;
    auto *right = new QGridLayout;
    left->setVerticalSpacing(1);
    right->setVerticalSpacing(2);
    left->setHorizontalSpacing(8);
    right->setHorizontalSpacing(8);
    left->setColumnStretch(1, 1);
    right->setAlignment(Qt::AlignTop);
    for (size_t i = 0; i < d->captions.size(); ++i) {
        auto *name = d->captions[i] = i == Load ? (d->loadCaption = new InfoLabel) : new QLabel;
        auto *label = d->values[i] = new InfoLabel;
        label->setTextFormat(Qt::PlainText);
        if (i <= Speed) {
            left->addWidget(name, 0, i);
            left->addWidget(label, 1, i, Qt::AlignTop);
        } else if (i < Cores) {
            // Parent optional cells now, but keep them out of the initial layout.
            name->setParent(this);
            label->setParent(this);
            name->hide();
            label->hide();
        } else {
            right->addWidget(name, i - Cores, 0);
            right->addWidget(label, i - Cores, 1);
        }
    }
    d->temperatureColors = temperatureColors(d->values[Temperature]->palette(), KColorScheme::Window,
                                              QPalette::WindowText, QPalette::Window);
    details->addLayout(left, 1);
    details->addLayout(right);
    layout->addLayout(details);
    const auto speedTip = [this](const CpuSpeed &speed, Detail field) {
        const bool combined = field == Speed;
        const auto loc = locale();
        QString tip = dash;
        if (speed.state == CpuSpeedState::BusyWithoutClocks)
            tip = tr("Unavailable (busy CPUs have no clock reading)");
        else if (speed.state == CpuSpeedState::NoClocks)
            tip = tr("Unavailable (no clock readings)");
        else if (speed.mhz) {
            tip = mhz(*speed.mhz, loc);
            tip += speed.state == CpuSpeedState::Idle ? tr("\nPlain mean (no busy CPU)")
                : speed.clock.precise ? tr("\nAverage clock of each CPU while it was busy over the last interval "
                                           "(APERF/MPERF), weighted by its busy time.")
                : tr("\nLatest clock reading of each CPU, weighted by its busy time over the last interval. "
                     "Can be far off when the load came in short bursts.");
            if (speed.state == CpuSpeedState::Partial)
                tip += tr("\n%1 of %2 busy CPUs had no clock").arg(loc.toString(speed.missingBusyClocks),
                                                                 loc.toString(speed.busyCpus));
        }
        if (speed.clock.precise) {
            if (speed.idleCause == CpuClockNote::TooIdle)
                tip += tr("\nToo little activity for precise clocks");
            else if (speed.idleCause == CpuClockNote::Restarting)
                tip += tr("\nPrecise clocks restarting on these cores");
            else if (speed.idleCause == CpuClockNote::Failed)
                tip += tr("\nCounter read failed on these cores");
            const auto coverage = combined ? tr("\nPrecise clocks for %1 of %2 CPUs")
                : field == PSpeed ? tr("\nPrecise clocks for %1 of %2 P-cores")
                                  : tr("\nPrecise clocks for %1 of %2 E-cores");
            tip += coverage.arg(loc.toString(speed.preciseCpus), loc.toString(speed.onlineCpus));
        } else if (speed.clock.reason != CpuClockReason::None) {
            tip += tr("\nPrecise clocks unavailable: %1; showing the latest clock readings.")
                       .arg(clockReasonText(speed.clock));
        }
        const auto clock = [&](const CpuClockReading &reading) {
            return reading.mhz ? mhz(*reading.mhz, loc) : tr("clock unavailable");
        };
        const auto cpu = [&](const CpuClockReading &reading) {
            const auto id = loc.toString(reading.cpu);
            if (combined && reading.kind == CpuKind::Performance)
                return tr("%1, P-core").arg(id);
            if (combined && reading.kind == CpuKind::Efficiency)
                return tr("%1, E-core").arg(id);
            return id;
        };
        if (speed.busiest)
            tip += tr("\nBusiest CPU %1: %2").arg(cpu(*speed.busiest), clock(*speed.busiest));
        if (speed.highest)
            tip += tr("\nHighest reported clock: CPU %1, %2").arg(cpu(*speed.highest), clock(*speed.highest));
        if (speed.plainMeanMHz)
            tip += tr("\nMean of all reported clocks (includes idle CPUs): %1").arg(mhz(*speed.plainMeanMHz, loc));
        return tip;
    };
    d->values[Speed]->tip = [this, speedTip] { return speedTip(d->v.speed, Speed); };
    d->values[PSpeed]->tip = [this, speedTip] { return speedTip(d->v.pSpeed, PSpeed); };
    d->values[ESpeed]->tip = [this, speedTip] { return speedTip(d->v.eSpeed, ESpeed); };
    d->values[Temperature]->tip = [this] {
        const auto &v = d->v;
        if (v.reading || v.hasTemperatureSensors == false)
            return QString{};
        if (v.temperatureReason != CpuTemperatureReason::None)
            return tr("Unavailable (%1)").arg(temperatureReasonText(v.temperatureReason));
        const auto loc = locale();
        QStringList lines;
        if (!v.packages.isEmpty()) {
            const auto &limits = v.packages.first().limits;
            const bool mixed = std::ranges::any_of(v.packages, [&](const auto &pkg) { return pkg.limits != limits; });
            for (const auto &pkg : v.packages) {
                const auto format = pkg.kind == CpuTemperatureKind::Node ? tr("Node %1: %2 °C") : tr("Package %1: %2 °C");
                const auto line = format.arg(loc.toString(pkg.package), number(pkg.celsius, 0, loc));
                lines << temperatureLine(line, pkg.state, mixed ? temperatureLimitsText(pkg.limits, loc, true) : QString{});
            }
            // On servers "node" usually means a NUMA node (#188). Kept short: Qt
            // measures the whole text again for every new reading.
            if (std::ranges::count(v.packages, CpuTemperatureKind::Node, &PackageTemperature::kind) > 1)
                lines << tr("These aren't NUMA nodes.");
            if (!mixed)
                lines << temperatureLimitsText(limits, loc);
        } else if (v.hottestCore) {
            const auto line = tr("Hottest core: %1 °C").arg(number(*v.hottestCore, 0, loc));
            if (const auto &fallback = v.coreTemperatureFallback) {
                const auto &hottest = fallback->hottest;
                if (const auto &other = fallback->moreSevere) {
                    lines << temperatureLine(line, hottest.state, temperatureLimitsText(hottest.limits, loc, true));
                    lines << temperatureLine(tr("Core %1: %2 °C").arg(loc.toString(other->core), loc.toString(other->celsius)),
                                             other->state, temperatureLimitsText(other->limits, loc, true));
                } else {
                    lines << temperatureLine(line, hottest.state) << temperatureLimitsText(hottest.limits, loc);
                }
            } else {
                lines << line << temperatureLimitsText({}, loc);
            }
        }
        return lines.join(u'\n');
    };
    d->values[Power]->tip = [this] {
        const auto &v = d->v;
        if (v.powerReason != CpuPowerReason::None)
            return tr("Unavailable (%1)").arg(cpuPowerReasonText(v.powerReason));
        if (v.watts)
            return tr("%1 W\nAverage package power over the measured interval (RAPL)").arg(number(*v.watts, 1, locale()));
        return tr("Measuring package power");
    };
    d->values[Threads]->tip = [this] {
        QStringList lines;
        if (!d->v.offline.isEmpty())
            lines << tr("Offline CPUs: %1").arg(cpuList(d->v.offline, locale()));
        if (d->v.onlineUnknown)
            lines << tr("Online state unavailable for some CPUs");
        return lines.join(u'\n');
    };
    d->values[Favored]->tip = [this] { return d->favoredTip; };
    d->values[MaxClock]->tip = [this] { return d->maxTip; };
    // Load average in plain words, for people who have never met the term
    // (user, 2026-12-17), on the caption and the numbers. Linux counts
    // tasks running or waiting for a CPU plus tasks in uninterruptible
    // waits (mostly disk), averaged with more weight on recent moments:
    // hence "about" and the disk paragraph. Built only on hover.
    const auto loadTip = [this] {
        const auto &v = d->v;
        const auto loc = locale();
        QStringList parts{tr("How busy your CPU has been: about how many tasks were running or waiting for their turn, "
                             "on average.")};
        if (v.load && !v.reading) {
            parts << tr("%1 over the last minute\n%2 over the last 5 minutes\n%3 over the last 15 minutes")
                         .arg(number((*v.load)[0], 2, loc), number((*v.load)[1], 2, loc), number((*v.load)[2], 2, loc));
        }
        parts << tr("For example, %1 means one task's worth of work on average, and %2 half of that. If the first "
                    "number is the biggest, things got busier recently; if it's the smallest, they're calming down.")
                     .arg(number(1, 2, loc), number(0.5, 2, loc));
        if (v.threads && *v.threads > 0) {
            parts << (*v.threads == 1
                    ? tr("This computer can run one task at once, on its one thread. Think of a checkout with one till:\n"
                         "• Below 1, the task gets the till right away.\n"
                         "• At 1, the till is always busy.\n"
                         "• Above 1, tasks queue up and things can feel slower.")
                    : tr("This computer can run %1 tasks at once, one per thread. Think of a checkout with %1 tills:\n"
                         "• Below %1, every task gets a till right away.\n"
                         "• At %1, every till is busy.\n"
                         "• Above %1, tasks queue up and things can feel slower.")
                          .arg(loc.toString(*v.threads)));
        }
        parts << tr("Tasks waiting on the disk count too, so a high number while CPU usage is low usually means a "
                    "busy disk, not a busy CPU.");
        // Rich text so Qt wraps it into a readable column.
        return u"<qt>"_s + parts.join(u"\n\n"_s).toHtmlEscaped().replace(u'\n', u"<br>"_s) + u"</qt>"_s;
    };
    d->values[Load]->tip = loadTip;
    d->loadCaption->tip = loadTip;
    retranslate();
}
void CpuPage::retranslate()
{
    d->heading->setText(tr("CPU"));
    d->processor->setAccessibleName(tr("Processor"));
    d->graphCaption->setText(tr("% usage over 2 minutes"));
    d->graph->retranslate();
    d->cores->retranslate();
    d->legendP->setText(tr("P-cores"));
    d->legendE->setText(tr("E-cores"));
    d->toggles[0]->setText(tr("Total"));
    d->toggles[1]->setText(tr("Per core"));
    const QStringList names = { tr("Usage"), tr("Speed"), tr("P speed"), tr("E speed"),
        tr("Temperature"), tr("Power"), tr("Cores"), tr("Threads"), tr("Favored"), tr("Max clock"), tr("Load average") };
    for (qsizetype i = 0; i < names.size(); ++i) {
        d->captions[i]->setText(names[i]);
        d->values[i]->setAccessibleName(names[i]);
    }
}
CpuPage::~CpuPage() = default;
int CpuPage::requiredWidth(const QFont &normal, const QFont &small, int cpus)
{
    ColumnMetrics m(normal, small, std::max(0, cpus - 1), QLocale());
    return m.units + 6 + m.cell * std::clamp(cpus, 1, ColumnCap)
        + (cpus > ColumnCap ? QApplication::style()->pixelMetric(QStyle::PM_ScrollBarExtent) : 0);
}
void CpuPage::setView(const CpuPageView &view)
{
    d->preview = true;
    d->graph->useHistory(nullptr);
    const auto &hardware = static_cast<const CpuPageHardware &>(view);
    if (static_cast<const CpuPageHardware &>(d->v) != hardware) {
        static_cast<CpuPageHardware &>(d->v) = hardware;
        d->staticDirty = d->formatDirty = true;
    }
    d->v.history = view.history;
    d->v.cpus = view.cpus;
    d->coresDirty = true;
    applyReadings(view, true);
}
void CpuPage::setMachine(const MachineInfo *machine)
{
    if (d->preview || d->machine == machine)
        return;
    d->machine = machine;
    static_cast<CpuPageHardware &>(d->v) = cpuHardware(machine);
    d->staticDirty = d->formatDirty = d->pending = true;
    if (!d->onlineSampled && machine) {
        updateOnlineDetails(d->v, machine->cpuTopology);
        d->changedTips.set(Threads);
    }
}
void CpuPage::setSampleView(const CpuSnapshot *sample, std::optional<double> usage, std::optional<double> capacity,
                            qint64 end, bool regular, bool retainSpeed)
{
    if (d->preview)
        return;
    auto view = cpuReadings(sample, regular);
    view.usage = usage;
    view.pCapacity = capacity;
    view.endTimeMs = end;
    if (sample) {
        d->onlineSampled = true;
    } else {
        view.offline = d->v.offline;
        view.onlineUnknown = d->v.onlineUnknown;
    }
    if (retainSpeed) {
        view.speed = d->v.speed;
        view.pSpeed = d->v.pSpeed;
        view.eSpeed = d->v.eSpeed;
    }
    if (view.powerPresence == CpuPowerPresence::Unknown) {
        view.powerPresence = d->v.powerPresence;
        view.powerReason = d->v.powerReason;
    }
    applyReadings(std::move(view), regular || !sample);
}
void CpuPage::setTemperatureSensorPresence(const CpuSnapshot &sample)
{
    if (!sample.temperatureSensorsKnown
        || (d->v.hasTemperatureSensors == sample.hasTemperatureSensors
            && d->v.hasCoreTemperatureSensors == sample.hasCoreTemperatureSensors)) {
        return;
    }
    CpuPageReadings readings = d->v;
    readings.hasTemperatureSensors = sample.hasTemperatureSensors;
    readings.hasCoreTemperatureSensors = sample.hasCoreTemperatureSensors;
    applyReadings(std::move(readings), false);
}
void CpuPage::setCoreReadings(const MachineInfo *machine, std::span<const CpuReading> readings, bool regular,
                              std::span<const CpuReading> temperatures)
{
    const bool sameIds = std::ranges::equal(d->readingIds, readings, {}, std::identity{}, &CpuReading::cpu);
    if (machine != d->coreMachine || !sameIds) {
        d->coreMachine = machine;
        d->readingIds.clear();
        d->readingIds.reserve(readings.size());
        for (const auto &reading : readings)
            d->readingIds.append(reading.cpu);
        d->v.cpus = cpuColumns(machine, readings, regular, temperatures);
    } else {
        updateColumnReadings(d->v.cpus, machine, readings, regular, temperatures);
    }
    d->coresDirty = true;
    if (isVisible() && showingLiveCores())
        refreshVisibleGraph();
}
void CpuPage::setHistoryFrozen(bool frozen)
{
    if (d->preview || !m_liveHistory || frozen == bool(m_frozenHistory))
        return;
    // Keep the displayed end and scale even as the live ring rolls over.
    m_frozenHistory = frozen ? std::make_unique<CpuHistory>(*m_liveHistory) : nullptr;
    d->graph->useHistory(m_frozenHistory ? m_frozenHistory.get() : m_liveHistory);
}

void CpuPage::showHistoryThrough(qint64 end)
{
    if (!d->v.endTimeMs || end > *d->v.endTimeMs) {
        d->v.endTimeMs = end;
        d->plotDirty = true;
        if (isVisible())
            refreshVisibleGraph();
    }
}
bool CpuPage::showingLiveCores() const
{
    return !d->preview && d->views->currentIndex() == 1;
}
void CpuPage::applyReadings(CpuPageReadings readings, bool refreshPlot)
{
    const auto &v = d->v;
    const bool usage = v.usage != readings.usage;
    const auto checkSpeed = [&](Detail cell, const CpuSpeed &old, const CpuSpeed &next) {
        if (old.mhz != next.mhz || old.unavailable() != next.unavailable())
            d->changedValues.set(cell);
        if (speedTipChanged(old, next))
            d->changedTips.set(cell);
    };
    checkSpeed(Speed, v.speed, readings.speed);
    if (readings.pCapacity) {
        checkSpeed(PSpeed, v.pSpeed, readings.pSpeed);
        checkSpeed(ESpeed, v.eSpeed, readings.eSpeed);
    }
    if (!d->preview && !readings.hasTemperatureSensors.has_value()) {
        readings.hasTemperatureSensors = v.hasTemperatureSensors;
        readings.hasCoreTemperatureSensors = v.hasCoreTemperatureSensors;
    }
    const bool temperature = v.packages != readings.packages || v.hottestCore != readings.hottestCore
        || v.coreTemperatureFallback != readings.coreTemperatureFallback
        || v.temperatureReason != readings.temperatureReason || v.hasTemperatureSensors != readings.hasTemperatureSensors;
    d->coresDirty |= v.hasCoreTemperatureSensors != readings.hasCoreTemperatureSensors;
    const bool power = v.watts != readings.watts || v.powerReason != readings.powerReason
        || v.powerPresence != readings.powerPresence;
    if (usage)
        d->changedValues.set(Usage);
    if (v.load != readings.load) {
        d->changedValues.set(Load);
        d->changedTips.set(Load);
    }
    if (temperature) {
        d->changedValues.set(Temperature);
        d->changedTips.set(Temperature);
    }
    if (power) {
        d->changedValues.set(Power);
        d->changedTips.set(Power);
    }
    if (v.offline != readings.offline || v.onlineUnknown != readings.onlineUnknown)
        d->changedTips.set(Threads);
    d->plotDirty |= refreshPlot || v.pCapacity != readings.pCapacity || usage;
    static_cast<CpuPageReadings &>(d->v) = std::move(readings);
    d->pending = true;
    if (isVisible()) {
        apply();
        refreshVisibleGraph();
    }
}
void CpuPage::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (d->pending)
        apply();
    refreshVisibleGraph();
}
void CpuPage::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (d
        && (e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange
            || e->type() == QEvent::PaletteChange || e->type() == QEvent::LocaleChange
            || e->type() == QEvent::LanguageChange)) {
        if (e->type() == QEvent::LanguageChange)
            retranslate();
        if (e->type() == QEvent::PaletteChange)
            d->temperatureColors = temperatureColors(palette(), KColorScheme::Window, QPalette::WindowText, QPalette::Window);
        if (e->type() != QEvent::PaletteChange)
            d->staticDirty = d->formatDirty = true;
        d->pending = true;
        d->appearanceDirty = true;
        d->plotDirty = true;
        d->coresDirty = true;
        if (isVisible()) {
            apply();
            refreshVisibleGraph();
        }
    }
}
void CpuPage::apply()
{
    const auto &v = d->v;
    d->pending = false;
    const bool appearance = std::exchange(d->appearanceDirty, false);
    if (appearance) {
        const int oneRow = CpuCoresView::minimumRowHeight(
            fontMetrics().height(), QFontMetrics(smallFont()).height(), false);
        d->views->setMinimumHeight(std::max(6 * fontMetrics().lineSpacing(), oneRow));
        auto legendColor = [](QLabel *l, QColor color) {
            if (l->palette().color(QPalette::WindowText) == color)
                return;
            QPalette p = l->palette();
            p.setColor(QPalette::WindowText, color);
            l->setPalette(p);
        };
        const QColor activeHighlight = palette().color(QPalette::Active, QPalette::Highlight);
        legendColor(d->legendPMark, activeHighlight);
        legendColor(d->legendEMark, secondaryGraphColor(activeHighlight));
        d->large = font();
        if (d->large.pointSizeF() > 0)
            d->large.setPointSizeF(d->large.pointSizeF() + 2);
        else
            d->large.setPixelSize(d->large.pixelSize() + 3);
    }
    if (d->staticDirty)
        applyStaticTexts();
    if (d->hybrid != v.pCapacity.has_value()) {
        d->hybrid = v.pCapacity.has_value();
        for (auto *label : { d->legendPMark, d->legendP, d->legendEMark, d->legendE })
            label->setVisible(*d->hybrid);
    }
    const auto loc = locale();
    auto &labels = d->values;
    const bool split = v.pCapacity.has_value();
    const bool known = v.powerPresence != CpuPowerPresence::Unknown;
    const bool showTemperature = known && v.hasTemperatureSensors.value_or(true);
    const bool showPower = v.powerPresence == CpuPowerPresence::Present;
    if (labels[PSpeed]->isHidden() == split || labels[Temperature]->isHidden() == showTemperature
        || labels[Power]->isHidden() == showPower) {
        auto *grid = d->detailsGrid;
        const auto place = [&](Detail cell, bool visible, int row, int column, int span = 1) {
            auto *label = labels[cell];
            auto *caption = d->captions[cell];
            if (!label->isHidden()) {
                grid->removeWidget(caption);
                grid->removeWidget(label);
                if (!visible && label->hover.owns(label))
                    QToolTip::hideText();
            }
            if (visible) {
                grid->addWidget(caption, row, column, 1, span);
                grid->addWidget(label, row + 1, column, 1, span, Qt::AlignTop);
                if (label->isHidden())
                    d->changedValues.set(cell);
            }
            caption->setVisible(visible);
            label->setVisible(visible);
        };
        place(PSpeed, split, 2, 0);
        place(ESpeed, split, 2, 1);
        const int bottom = split ? 4 : 2;
        place(Temperature, showTemperature, bottom, 0, showPower ? 1 : 2);
        place(Power, showPower, bottom, showTemperature ? 1 : 0, showTemperature ? 1 : 2);
    }
    const bool format = std::exchange(d->formatDirty, false);
    if (format) {
        d->changedValues.set();
        d->changedTips.set();
    }
    const auto setValueFont = [&](Detail cell, bool unavailable) {
        const auto chosen = unavailable ? font() : d->large;
        if (labels[cell]->font() != chosen)
            labels[cell]->setFont(chosen);
    };
    const auto syncSpeed = [&](Detail cell, const CpuSpeed &speed) {
        if (!d->changedValues[cell])
            return;
        setValueFont(cell, speed.unavailable());
        const auto text = v.reading ? tr("Reading…")
            : speed.mhz             ? ghz(*speed.mhz, 2, loc)
            : speed.unavailable()   ? tr("Unavailable") : dash;
        labels[cell]->sync(text);
    };
    syncSpeed(Speed, v.speed);
    if (split) {
        syncSpeed(PSpeed, v.pSpeed);
        syncSpeed(ESpeed, v.eSpeed);
    }
    if (d->changedValues[Usage])
        setValueFont(Usage, false);
    if (showPower && d->changedValues[Power]) {
        auto *power = labels[Power];
        const bool error = v.powerReason != CpuPowerReason::None;
        setValueFont(Power, error);
        power->setWordWrap(error);
        power->sync(error ? tr("Unavailable (%1)").arg(cpuPowerReasonText(v.powerReason))
                          : value(v.watts, 1, u" W"_s, loc));
    }
    if (showTemperature && d->changedValues[Temperature])
        setValueFont(Temperature, v.temperatureReason != CpuTemperatureReason::None);
    if (d->changedValues[Temperature] || appearance) {
        using State = CpuTemperatureState;
        State state = State::Normal;
        if (showTemperature && !v.reading && v.temperatureReason == CpuTemperatureReason::None
            && (d->preview || v.hasTemperatureSensors.has_value())) {
            if (!v.packages.isEmpty())
                state = std::ranges::max(v.packages, {}, &PackageTemperature::state).state;
            else if (const auto &fallback = v.coreTemperatureFallback)
                state = fallback->moreSevere ? fallback->moreSevere->state : fallback->hottest.state;
        }
        const auto prior = std::exchange(d->temperatureState, state);
        if (state != State::Normal && (prior != state || appearance)) {
            QPalette warning;
            for (const auto group : temperatureGroups)
                warning.setColor(group, QPalette::WindowText, d->temperatureColors[group][static_cast<size_t>(state) - 1]);
            labels[Temperature]->setPalette(warning);
        } else if (prior != state) {
            labels[Temperature]->setPalette(QPalette());
        }
        if (prior != state || format) {
            labels[Temperature]->setAccessibleDescription(state == State::High ? tr("High")
                : state == State::Critical ? tr("Critical") : QString{});
        }
    }
    if (v.reading) {
        for (const auto i : {Usage, Temperature, Load})
            labels[i]->sync(tr("Reading…"));
    } else {
        if (d->changedValues[Usage])
            labels[Usage]->sync(value(v.usage, 1, u"%"_s, loc));
        if (showTemperature && d->changedValues[Temperature]) {
            auto temp = v.hottestCore;
            if (!v.packages.isEmpty())
                temp = std::ranges::max(v.packages, {}, &PackageTemperature::celsius).celsius;
            if (!d->preview && !v.hasTemperatureSensors.has_value())
                labels[Temperature]->sync(tr("Reading…"));
            else
                labels[Temperature]->sync(v.temperatureReason == CpuTemperatureReason::None
                                    ? value(temp, 0, u" °C"_s, loc) : tr("Unavailable"));
        }
        if (d->changedValues[Load])
            labels[Load]->sync(v.load ? tr("%1 · %2 · %3").arg(number((*v.load)[0], 2, loc),
                                         number((*v.load)[1], 2, loc), number((*v.load)[2], 2, loc))
                                   : dash);
    }
    for (size_t i = 0; i < labels.size(); ++i) {
        if (d->changedTips[i])
            labels[i]->hover.refresh(labels[i]);
    }
    if (d->changedTips[Load])
        d->loadCaption->hover.refresh(d->loadCaption);
    d->changedTips.reset();
    d->changedValues.reset();
}
void CpuPage::applyStaticTexts()
{
    d->staticDirty = false;
    const auto &v = d->v;
    const auto loc = locale();
    d->processor->sync(v.processor.isEmpty() ? (v.reading ? tr("Reading…") : dash) : v.processor);
    d->processor->hover.refresh(d->processor);

    const auto count = [&loc](std::optional<int> n) { return n ? loc.toString(*n) : dash; };
    QString cores = count(v.cores);
    if (v.pCores && v.eCores)
        cores += tr(" (%1 P + %2 E)").arg(count(v.pCores), count(v.eCores));
    auto &labels = d->values;
    labels[Cores]->sync(v.reading ? tr("Reading…") : cores);
    labels[Threads]->sync(v.reading ? tr("Reading…") : count(v.threads));
    labels[Favored]->sync((v.favored.size() == 1 ? tr("CPU %1") : tr("CPUs %1")).arg(cpuList(v.favored, loc)));
    labels[Favored]->setVisible(!v.favored.isEmpty());
    d->captions[Favored]->setVisible(!v.favored.isEmpty());
    d->favoredTip = tr("favored core: the scheduler prefers it for the busiest threads");

    QStringList clocks;
    const auto maxP = std::max(v.favoredPClocks.maxMHz, v.otherPClocks.maxMHz);
    if (maxP)
        clocks << tr("%1 P").arg(ghz(*maxP, 1, loc));
    if (v.eClocks.maxMHz)
        clocks << tr("%1 E").arg(ghz(*v.eClocks.maxMHz, 1, loc));
    if (v.plainClocks.maxMHz)
        clocks << ghz(*v.plainClocks.maxMHz, 1, loc);
    labels[MaxClock]->sync(clocks.join(tr(" · ")));
    labels[MaxClock]->setVisible(!clocks.isEmpty());
    d->captions[MaxClock]->setVisible(!clocks.isEmpty());

    QStringList lines;
    const auto add = [&](const CpuPageHardware::ClockLimits &limits, const QString &max, const QString &base) {
        if (limits.maxMHz)
            lines << max.arg(mhz(*limits.maxMHz, loc));
        if (limits.baseMHz)
            lines << base.arg(mhz(*limits.baseMHz, loc));
    };
    add(v.plainClocks, tr("Maximum: %1"), tr("Base clock: %1"));
    add(v.favoredPClocks, tr("Favored P-cores: %1"), tr("Favored P-core base clock: %1"));
    add(v.otherPClocks, v.favored.isEmpty() ? tr("P-cores: %1") : tr("Other P-cores: %1"),
        v.favored.isEmpty() ? tr("P-core base clock: %1") : tr("Other P-core base clock: %1"));
    add(v.eClocks, tr("E-cores: %1"), tr("E-core base clock: %1"));
    d->maxTip = lines.join(u'\n');
}
void CpuPage::refreshVisibleGraph()
{
    if (d->views->currentIndex() == 0 && d->plotDirty) {
        d->graph->sync();
        d->plotDirty = false;
    } else if (d->views->currentIndex() == 1 && d->coresDirty) {
        d->cores->sync(d->v);
        d->coresDirty = false;
    }
}
}

#include "cpupage.moc"
