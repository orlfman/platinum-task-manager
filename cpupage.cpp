#include "cpupage.h"
#include "cpudata.h"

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
QString number(double v, int precision) { return QLocale().toString(v, 'f', precision); }
QString value(std::optional<double> v, int precision, const QString &unit)
{
    return v ? number(*v, precision) + unit : dash;
}
QString mhz(double v) { return QLocale().toString(qRound64(v)) + u" MHz"_s; }
QString ghz(double v, int digits) { return number(v / 1000, digits) + u" GHz"_s; }
QFont smallFont() { return QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont); }
struct ColumnMetrics {
    int units, cell, normalHeight, smallHeight;
    ColumnMetrics(const QFont &normal, const QFont &small, int maxCpu = 31)
    {
        QFontMetrics fm(normal), sm(small);
        units = sm.horizontalAdvance(u"GHz"_s) + 4;
        int digit = 0;
        for (int i = 0; i < 10; ++i)
            digit = std::max(digit, sm.horizontalAdvance(QLocale().toString(i)));
        const QString sampleId = QLocale().toString(std::max(0, maxCpu)) + u'•';
        cell
            = std::max({ 3 * digit, sm.horizontalAdvance(number(9.9, 1)), fm.horizontalAdvance(sampleId) }) + 2;
        normalHeight = fm.height();
        smallHeight = sm.height();
    }
};
QColor efficiencyColor(QColor p)
{
    if (p.hslSaturation() < 28)
        return QColor::fromHsl(
            p.hslHue(), p.hslSaturation(), p.lightness() < 128 ? p.lightness() + 72 : p.lightness() - 72);
    return QColor::fromHsl((p.hslHue() + 70) % 360, p.hslSaturation(), p.lightness());
}
class Hover
{
    // Qt displays one tooltip for the process. Claiming it also relinquishes
    // the previous CPU widget's claim if a new tip arrives before Leave.
    inline static Hover *owner = nullptr;
    void release() { if (owner == this) owner = nullptr; }
    QPoint local;

public:
    ~Hover() { release(); }
    template <class F> bool handle(QWidget *w, QEvent *e, F tip)
    {
        switch (e->type()) {
        case QEvent::ToolTip: {
            auto *help = static_cast<QHelpEvent *>(e);
            local = help->pos();
            const QString text = tip(local);
            if (text.isEmpty())
                QToolTip::hideText();
            else
                QToolTip::showText(help->globalPos(), text, w);
            owner = text.isEmpty() ? nullptr : this;
            return true;
        }
        case QEvent::Hide:
        case QEvent::Leave:
        case QEvent::MouseButtonPress:
            release();
            break;
        default:
            break;
        }
        return false;
    }
    void refresh(QWidget *w)
    {
        if (owner == this && QToolTip::isVisible() && w->isVisible()) {
            QHelpEvent event(QEvent::ToolTip, local, w->mapToGlobal(local));
            QApplication::sendEvent(w, &event);
        } else
            release();
    }
};
class InfoLabel final : public QLabel
{
public:
    using QLabel::QLabel;
    std::function<QString()> tip;
    Hover hover;
    QString full;
    bool elide = false;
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
        if (tip && hover.handle(this, e, [this](QPoint) { return tip(); }))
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
        eFill = efficiencyColor(pFill);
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
        setAccessibleName(tr("CPU usage over 2 minutes"));
        poly.reserve(2 * CpuHistory::Capacity + 2);
        colors();
    }
    void sync();
    void useViewHistory() { liveHistory = nullptr; }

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
    if (width() < 2)
        return { };
    qint64 t = end - SpanMs + qRound64(double(pos.x()) * SpanMs / (width() - 1));
    const CpuPoint *nearest = nullptr;
    qint64 distance = 1201;
    for (qsizetype i = 0; i < pointCount(); ++i) {
        const auto &pt = point(i);
        const auto candidate = std::abs(pt.timeMs - t);
        if (pt.timeMs >= end - SpanMs && pt.timeMs <= end && candidate <= distance) {
            nearest = &pt;
            distance = candidate;
        }
    }
    if (!nearest || !nearest->p || distance > 1200)
        return { };
    const double e = nearest->e.value_or(0.);
    QString text = tr("%1 s ago: %2%")
                       .arg(QLocale().toString(qRound64((end - nearest->timeMs) / 1000.)), number(*nearest->p + e, 1));
    if (nearest->e)
        text += tr(" (P-cores %1%, E-cores %2%)").arg(number(*nearest->p, 1), number(e, 1));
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
        if (pt.timeMs > end || end - pt.timeMs > SpanMs)
            continue;
        last = &pt;
        if (!pt.p)
            continue;
        double total = *pt.p + pt.e.value_or(0.);
        low = std::min(low.value_or(total), total);
        high = std::max(high.value_or(total), total);
    }
    QString description = tr("Current %1").arg(value(v.usage, 1, u"%"_s));
    if (v.usage && last && last->p && last->e)
        description += tr(", P-cores %1%, E-cores %2%").arg(number(*last->p, 1), number(*last->e, 1));
    description += tr(", minimum %1, maximum %2").arg(value(low, 1, u"%"_s), value(high, 1, u"%"_s));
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
        if (!first.p || first.timeMs < end - SpanMs || first.timeMs > end) {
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
    const QStringList titles = { tr("CPUs"), tr("P-cores"), tr("E-cores") };
    const QStringList units = { u"GHz"_s, u"°C"_s };
    struct Cell {
        CpuColumn data;
        QString id, usage, clock, temp;
        std::optional<int> temperatureOwner;
        int idText = 0, usageText = 0, clockText = 0, tempText = 0;
    };
    QList<Cell> cells;
    QFont small = smallFont();
    CoreTextCache normalText, smallText;
    std::array<int, 3> titleText {};
    std::array<int, 2> unitText {};
    int dashText = 0;
    int maxCpuId = 31;
    ColumnMetrics metrics { font(), small, maxCpuId };
    QBrush track, pFill, eFill;
    QPen text, muted, divider, pUsage, eUsage;
    Hover hover;
    int columns = 1, rowHeight = 1, barHeight = 1;
    bool numbers = true;
    int scrollWidth = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    static constexpr int Gap = 6;
    static constexpr int UsagePadding = 2;
    int yAt(int i) const { return (i / columns) * rowHeight - verticalScrollBar()->value(); }
    std::array<int, ColumnCap + 1> edges { };
    int xAt(int col) const { return edges[col]; }
    void updateColors();
    void prepareText();
    void refreshText();
    void geometry();
    QString tip(QPoint pos) const;

public:
    QString accessibleValues() const
    {
        QStringList rows;
        rows.reserve(cells.size());
        for (const auto &cell : cells) {
            const auto &cpu = cell.data;
            QString row = tr("CPU %1").arg(QLocale().toString(cpu.cpu));
            if (cpu.favored)
                row += tr(", favored");
            if (cpu.online == true) {
                row += tr(", usage %1, clock %2, temperature %3")
                           .arg(value(cpu.usage, 1, u"%"_s), cpu.clockMHz ? mhz(*cpu.clockMHz) : dash,
                               value(cpu.temperature, 0, u" °C"_s));
            } else {
                row += cpu.online ? tr(", offline") : tr(", online state unavailable");
                if (cpu.temperature)
                    row += tr(", temperature %1").arg(value(cpu.temperature, 0, u" °C"_s));
            }
            if (cell.temperatureOwner)
                row += tr(", shared with CPU %1").arg(QLocale().toString(*cell.temperatureOwner));
            rows.append(row);
        }
        return rows.join(u'\n');
    }
    bool numberRowsVisible() const { return numbers; }
    int columnsPerRow() const { return columns; }
    int currentBarHeight() const { return barHeight; }
    static int minimumRowHeight(int normalHeight, int smallHeight, bool wrapped)
    {
        const int minBar = wrapped ? 2 * normalHeight : 10;
        // Even the tallest fill that needs its label above leaves a full line above it.
        const int usageRoom = 2 * smallHeight + UsagePadding - 1;
        return 2 * normalHeight + 2 * smallHeight + std::max(minBar, usageRoom) + 2;
    }
    CpuCoresView()
    {
        setObjectName(u"cpuCores"_s);
        setAccessibleName(tr("Per core CPU usage, clock and temperature"));
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        updateColors();
        prepareText();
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
        if (e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange) {
            small = smallFont();
            metrics = ColumnMetrics(font(), small, maxCpuId);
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
    const auto luminance = [](QColor color) {
        const auto linear = [](double c) {
            return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    };
    const double fill = luminance(fillColor) + 0.05;
    QColor best;
    double bestRatio = 0;
    for (const auto role : { QPalette::HighlightedText, QPalette::Text, QPalette::Base }) {
        const QColor color = palette.color(QPalette::Active, role);
        const double label = luminance(color) + 0.05;
        const double ratio = std::max(label, fill) / std::min(label, fill);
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
    const QColor eColor = efficiencyColor(pColor);
    track = pal.color(QPalette::AlternateBase);
    pFill = pColor;
    eFill = eColor;
    text = pal.color(QPalette::Text);
    muted = pal.color(QPalette::PlaceholderText);
    divider = pal.color(QPalette::Mid);
    pUsage = contrastingUsageText(pal, pColor);
    eUsage = contrastingUsageText(pal, eColor);
}
void CpuCoresView::prepareText()
{
    // Keep repeated values across samples while bounding the history of
    // distinct labels. Refresh all cell indexes together when it rolls over.
    if (normalText.entries.size() > std::max<qsizetype>(64, 2 * cells.size()))
        normalText.clear();
    if (smallText.entries.size() > std::max<qsizetype>(128, 4 * cells.size()))
        smallText.clear();
    auto *device = viewport();
    const QFont normalFont(font(), device);
    const QFont numberFont(small.resolve(font()), device);
    for (size_t i = 0; i < titleText.size(); ++i)
        titleText[i] = normalText.prepare(titles.at(i), normalFont, device);
    dashText = normalText.prepare(dash, normalFont, device);
    for (size_t i = 0; i < unitText.size(); ++i)
        unitText[i] = smallText.prepare(units.at(i), numberFont, device);
    for (auto &cell : cells) {
        cell.idText = normalText.prepare(cell.id, normalFont, device);
        cell.usageText = smallText.prepare(cell.usage, numberFont, device);
        cell.clockText = smallText.prepare(cell.clock, numberFont, device);
        cell.tempText = smallText.prepare(cell.temp, numberFont, device);
    }
}
void CpuCoresView::refreshText()
{
    normalText.clear();
    smallText.clear();
    prepareText();
    viewport()->update();
}
void CpuCoresView::sync(const CpuPageView &view)
{
    const auto previousCount = cells.size();
    cells.clear();
    cells.reserve(view.cpus.size());
    int highestCpu = 0;
    for (const auto &cpu : view.cpus) {
        highestCpu = std::max(highestCpu, cpu.cpu);
        Cell c { cpu, QLocale().toString(cpu.cpu), dash, dash, dash, {} };
        if (cpu.favored)
            c.id += u'•';
        if (cpu.online == true) {
            c.usage = value(cpu.usage, 0, { });
            c.temp = value(cpu.temperature, 0, { });
            if (cpu.clockMHz)
                c.clock = number(*cpu.clockMHz / 1000., 1);
        }
        cells.append(std::move(c));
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
    for (auto first = cells.begin(); first != cells.end();) {
        const auto end = std::find_if(first + 1, cells.end(), [&](const Cell &c) {
            return !sameCore(first->data, c.data);
        });
        const auto owner = std::find_if(first, end, [](const Cell &c) { return c.data.online == true; });
        if (owner != end && owner->data.temperatureReason != CpuCoreTemperatureReason::NotSampled) {
            for (auto sibling = first; sibling != end; ++sibling) {
                if (sibling == owner)
                    continue;
                sibling->temperatureOwner = owner->data.cpu;
                sibling->data.temperature = owner->data.temperature;
                sibling->data.temperatureReason = owner->data.temperatureReason;
                sibling->temp = u"–"_s;
            }
        }
        first = end;
    }
    bool geometryChanged = previousCount != cells.size();
    if (!cells.isEmpty() && highestCpu != maxCpuId) {
        maxCpuId = highestCpu;
        metrics = ColumnMetrics(font(), small, maxCpuId);
        geometryChanged = true;
    }
    if (geometryChanged)
        geometry();
    prepareText();
    hover.refresh(viewport());
    if (isVisible())
        viewport()->update();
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
    auto labelHeight = [&] { return 2 * metrics.normalHeight + (numbers ? 2 * metrics.smallHeight : 0); };
    auto minRowHeight = [&] {
        return minimumRowHeight(metrics.normalHeight, numbers ? metrics.smallHeight : 0, rowCount() > 1);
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
QString CpuCoresView::tip(QPoint pos) const
{
    int origin = xAt(0), extent = viewport()->width() - origin;
    if (pos.x() < origin || extent <= 0)
        return { };
    int col = ((pos.x() - origin + 1) * columns - 1) / extent;
    if (col < 0 || col >= columns)
        return { };
    int i = (pos.y() + verticalScrollBar()->value()) / rowHeight * columns + col;
    if (i < 0 || i >= cells.size())
        return { };
    const auto &cell = cells[i];
    const auto &d = cell.data;
    if (d.favored) {
        const int right = (xAt(col) + xAt(col + 1) + fontMetrics().horizontalAdvance(cells[i].id)) / 2;
        const QRect dot(right - fontMetrics().horizontalAdvance(u'•'), yAt(i) + metrics.normalHeight + barHeight,
                        fontMetrics().horizontalAdvance(u'•'), metrics.normalHeight);
        if (dot.contains(pos))
            return tr("favored core: the scheduler prefers it for the busiest threads");
    }
    QString text = tr("CPU %1").arg(QLocale().toString(d.cpu));
    if (d.type != CpuType::Plain)
        text += d.type == CpuType::Performance ? tr(" · P-core") : tr(" · E-core");
    if (d.favored)
        text += tr(" · favored");
    if (d.online == true) {
        text += tr("\nUsage: %1").arg(value(d.usage, 1, u"%"_s));
        // Before the first regular sample there is no clock yet, not a missing one (#75).
        text += tr("\nClock: %1").arg(d.clockMHz ? mhz(*d.clockMHz)
                                                 : d.noClock ? tr("unavailable (no clock reading)") : dash);
        if (d.maxMHz)
            text += tr(" (max %1)").arg(mhz(*d.maxMHz));
    } else {
        text += d.online ? tr("\nOffline") : tr("\nOnline state unavailable");
        if (!cell.temperatureOwner)
            return text;
    }
    if (d.temperature) {
        text += tr("\nTemperature: %1").arg(value(d.temperature, 0, u" °C"_s));
        if (d.package && d.core)
            text += tr(" (package %1, core %2)").arg(QLocale().toString(*d.package), QLocale().toString(*d.core));
    } else {
        switch (d.temperatureReason) {
        case CpuCoreTemperatureReason::NoCoretemp: text += tr("\nTemperature: unavailable (no coretemp sensor)"); break;
        case CpuCoreTemperatureReason::NoCoreSensor: text += tr("\nTemperature: unavailable (no sensor for this core)"); break;
        case CpuCoreTemperatureReason::ReadFailed: text += tr("\nTemperature: unavailable (read failed)"); break;
        default: text += tr("\nTemperature: %1").arg(dash); break;
        }
    }
    if (cell.temperatureOwner)
        text += tr("\nTemperature shared with CPU %1").arg(QLocale().toString(*cell.temperatureOwner));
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
        smallText.entries.at(unitText[1]).draw(p, QRect(0, clockY + sh, metrics.units, sh));
        for (int col = 0; col < count; ++col) {
            const auto &c = cells.at(first + col);
            const int x = xAt(col), w = xAt(col + 1) - x;
            const bool online = c.data.online == true;
            p.setPen(online ? text : muted);
            smallText.entries.at(c.clockText).draw(p, QRect(x, clockY, w, sh));
            smallText.entries.at(c.tempText).draw(p, QRect(x, clockY + sh, w, sh));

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

QString cpuList(const QList<int> &list)
{
    QStringList ids;
    for (int id : list)
        ids.append(QLocale().toString(id));
    if (ids.size() == 2 && QLocale().language() == QLocale::C)
        return QObject::tr("%1 and %2").arg(ids[0], ids[1]);
    return QLocale().createSeparatedList(ids);
}
} // namespace

void CpuHistory::append(CpuPoint point)
{
    while (m_size > 0 && (m_size == Capacity || (*this)[0].timeMs < point.timeMs - SpanMs)) {
        m_first = (m_first + 1) % Capacity;
        --m_size;
    }
    m_points[(m_first + m_size) % Capacity] = point;
    ++m_size;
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
    auto sensor = temperatures.begin();
    while (entry != topology.cend() || reading != readings.end()) {
        CpuColumn column;
        const bool known = entry != topology.cend() && (reading == readings.end() || entry->cpu <= reading->cpu);
        if (known) {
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
            column.online = entry->online;
            if (entry->maxKHz)
                column.maxMHz = double(*entry->maxKHz) / 1000.;
            ++entry;
        } else {
            column.cpu = reading->cpu;
        }
        if (reading != readings.end() && reading->cpu == column.cpu) {
            column.online = reading->online;
            if (regular && column.online == true) {
                column.usage = reading->usagePercent;
                column.clockMHz = reading->clockMHz;
                column.noClock = !reading->clockMHz;
            }
            ++reading;
        }
        while (sensor != temperatures.end() && sensor->cpu < column.cpu)
            ++sensor;
        if (sensor != temperatures.end() && sensor->cpu == column.cpu && column.online == true) {
            column.temperature = sensor->coreCelsius;
            column.temperatureReason = sensor->coreTemperatureReason;
        }
        columns.append(column);
    }
    return columns;
}

CpuPageView cpuPageView(const MachineInfo *machine, const CpuSnapshot *sample,
                        std::optional<double> usage, std::optional<double> capacity, bool regular,
                        bool includeCores, bool includeCoreTemperatures)
{
    CpuPageView view;
    if (!machine) {
        view.reading = true;
        return view;
    }
    view.processor = machine->cpuModel;
    view.usage = usage;
    view.pCapacity = capacity;
    view.cores = machine->cpuCores;
    view.threads = machine->cpuThreads;
    view.pCores = machine->performanceCores;
    view.eCores = machine->efficiencyCores;
    if (machine->favoredCores)
        view.favored = machine->favoredCores->cpus;
    const auto limits = [](const CpuClockLimits &clocks) -> CpuPageView::ClockLimits {
        const auto mhz = [](std::optional<quint64> kHz) -> std::optional<double> {
            return kHz ? std::optional(double(*kHz) / 1000) : std::nullopt;
        };
        return {mhz(clocks.maxKHz), mhz(clocks.baseKHz)};
    };
    view.plainClocks = limits(machine->plainClocks);
    view.favoredPClocks = limits(machine->favoredPClocks);
    view.otherPClocks = limits(machine->otherPClocks);
    view.eClocks = limits(machine->eClocks);

    if (includeCores) {
        const auto readings = sample ? std::span<const CpuReading>(sample->cpus) : std::span<const CpuReading>();
        view.cpus = cpuColumns(machine, readings, regular,
                               includeCoreTemperatures ? readings : std::span<const CpuReading>());
    }
    const auto online = [&](int cpu, std::optional<bool> state) {
        if (state == false)
            view.offline.append(cpu);
        view.onlineUnknown |= !state.has_value();
    };
    if (!sample) {
        for (const auto &cpu : machine->cpuTopology)
            online(cpu.cpu, cpu.online);
        return view;
    }
    for (const auto &cpu : sample->cpus)
        online(cpu.cpu, cpu.online);
    view.load = sample->load;
    for (const auto &pkg : sample->packageTemperatures)
        view.packages.append({pkg.packageId, double(pkg.celsius)});
    if (sample->temperatureFromCore)
        view.hottestCore = sample->hottestCoreCelsius;
    switch (sample->temperatureReason) {
    case CpuTemperatureReason::NoSensor: view.temperatureReason = QObject::tr("no CPU temperature sensor"); break;
    case CpuTemperatureReason::ReadFailed: view.temperatureReason = QObject::tr("could not read CPU temperature"); break;
    case CpuTemperatureReason::None: break;
    }
    if (regular) {
        view.speedMHz = sample->speedMHz;
        view.plainMeanMHz = sample->plainMeanMHz;
        view.noClocks = sample->noClocks;
        view.idleMean = sample->idleMean;
        if (sample->busiest)
            view.busiest = CpuClock{sample->busiest->cpu, sample->busiest->mhz};
        if (sample->fastest)
            view.fastest = CpuClock{sample->fastest->cpu, sample->fastest->mhz};
        if (sample->power) {
            view.watts = sample->power->watts;
            view.powerReason = cpuPowerReasonText(sample->power->reason);
        }
    }
    return view;
}

struct CpuPage::Contents {
    CpuPageView v;
    bool preview = false;
    bool pending = true;
    bool appearanceDirty = true;
    QFont large;
    bool plotDirty = true, coresDirty = true;
    CpuGraph *graph;
    CpuCoresView *cores;
    QStackedWidget *views;
    QLabel *legendP, *legendE, *legendPMark, *legendEMark;
    InfoLabel *processor;
    std::array<QLabel *, 9> captions;
    std::array<InfoLabel *, 9> values;
};
CpuPage::CpuPage(QWidget *parent, const CpuHistory *history)
    : QWidget(parent)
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
    layout->setSpacing(4);
    auto *heading = new QHBoxLayout;
    heading->addWidget(new QLabel(tr("CPU")));
    d->processor = new InfoLabel;
    d->processor->elide = true;
    d->processor->setAccessibleName(tr("Processor"));
    d->processor->setTextFormat(Qt::PlainText);
    d->processor->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    d->processor->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    d->processor->tip = [this] { return d->v.processor; };
    heading->addWidget(d->processor, 1);
    layout->addLayout(heading);
    d->views = new QStackedWidget;
    d->views->setMinimumHeight(6 * fontMetrics().lineSpacing());
    auto *total = new QWidget;
    auto *plot = new QVBoxLayout(total);
    plot->setContentsMargins(0, 0, 0, 0);
    plot->setSpacing(0);
    d->graph = new CpuGraph(d->v, history);
    plot->addWidget(d->graph, 1);
    auto *caption = new QHBoxLayout;
    caption->addWidget(new QLabel(tr("% usage over 2 minutes")));
    caption->addStretch();
    d->legendP = new QLabel(tr("P-cores"));
    d->legendE = new QLabel(tr("E-cores"));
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
    auto *switches = new QHBoxLayout;
    auto *group = new QButtonGroup(this);
    for (int i = 0; i < 2; ++i) {
        auto *button = new QPushButton(i ? tr("Per core") : tr("Total"));
        button->setCheckable(true);
        group->addButton(button, i);
        button->setChecked(i == 0);
        switches->addWidget(button);
    }
    switches->addStretch();
    layout->addLayout(switches);
    connect(group, &QButtonGroup::idClicked, d->views, &QStackedWidget::setCurrentIndex);
    connect(d->views, &QStackedWidget::currentChanged, this, [this] {
        if (!d->preview)
            Q_EMIT coreViewChanged(showingLiveCores());
        refreshVisibleGraph();
    });
    auto *details = new QHBoxLayout;
    details->setSpacing(12);
    auto *left = new QGridLayout;
    auto *right = new QGridLayout;
    left->setVerticalSpacing(1);
    right->setVerticalSpacing(2);
    left->setHorizontalSpacing(8);
    right->setHorizontalSpacing(8);
    left->setColumnStretch(1, 1);
    right->setAlignment(Qt::AlignTop);
    const QStringList names = { tr("Usage"), tr("Speed"), tr("Temperature"), tr("Power"), tr("Cores"),
        tr("Threads"), tr("Favored"), tr("Max clock"), tr("Load average") };
    for (int i = 0; i < names.size(); ++i) {
        auto *name = d->captions[i] = new QLabel(names[i]);
        auto *label = d->values[i] = new InfoLabel;
        label->setAccessibleName(names[i]);
        label->setTextFormat(Qt::PlainText);
        if (i < 4) {
            left->addWidget(name, 2 * (i / 2), i % 2);
            left->addWidget(label, 2 * (i / 2) + 1, i % 2, Qt::AlignTop);
        } else {
            right->addWidget(name, i - 4, 0);
            right->addWidget(label, i - 4, 1);
        }
    }
    d->values[3]->setWordWrap(true);
    details->addLayout(left, 1);
    details->addLayout(right);
    layout->addLayout(details);
    d->values[1]->tip = [this] {
        const auto &v = d->v;
        QString tip = v.noClocks ? tr("Unavailable (no clock readings)") : dash;
        if (v.speedMHz)
            tip = mhz(*v.speedMHz)
                + (v.idleMean ? tr("\nPlain mean (no busy CPU)") : tr("\nAverage weighted by CPU busy time"));
        const auto clock = [this](const CpuClock &reading) {
            return reading.mhz ? mhz(*reading.mhz) : tr("clock unavailable");
        };
        if (v.busiest)
            tip += tr("\nBusiest CPU %1: %2").arg(QLocale().toString(v.busiest->cpu), clock(*v.busiest));
        if (v.fastest)
            tip += tr("\nFastest CPU %1: %2").arg(QLocale().toString(v.fastest->cpu), clock(*v.fastest));
        if (v.plainMeanMHz)
            tip += tr("\nPlain mean: %1").arg(mhz(*v.plainMeanMHz));
        return tip;
    };
    d->values[2]->tip = [this] {
        if (!d->v.temperatureReason.isEmpty())
            return tr("Unavailable (%1)").arg(d->v.temperatureReason);
        QStringList lines;
        for (const auto &pkg : d->v.packages)
            lines << tr("Package %1: %2 °C").arg(QLocale().toString(pkg.package), number(pkg.celsius, 0));
        if (lines.isEmpty() && d->v.hottestCore)
            lines << tr("Hottest core: %1 °C").arg(number(*d->v.hottestCore, 0));
        return lines.join(u'\n');
    };
    d->values[3]->tip = [this] {
        const auto &v = d->v;
        if (!v.powerReason.isEmpty())
            return tr("Unavailable (%1)").arg(v.powerReason);
        if (v.watts)
            return tr("%1 W\nAverage package power over the measured interval (RAPL)").arg(number(*v.watts, 1));
        return tr("Measuring package power");
    };
    d->values[5]->tip = [this] {
        QStringList lines;
        if (!d->v.offline.isEmpty())
            lines << tr("Offline CPUs: %1").arg(cpuList(d->v.offline));
        if (d->v.onlineUnknown)
            lines << tr("Online state unavailable for some CPUs");
        return lines.join(u'\n');
    };
    d->values[6]->tip = [] { return tr("favored core: the scheduler prefers it for the busiest threads"); };
    d->values[7]->tip = [this] {
        const auto &v = d->v;
        QStringList lines;
        const auto add = [&](const CpuPageView::ClockLimits &clocks, const QString &max, const QString &base) {
            if (clocks.maxMHz)
                lines << max.arg(mhz(*clocks.maxMHz));
            if (clocks.baseMHz)
                lines << base.arg(mhz(*clocks.baseMHz));
        };
        add(v.plainClocks, tr("Maximum: %1"), tr("Base clock: %1"));
        add(v.favoredPClocks, tr("Favored P-cores: %1"), tr("Favored P-core base clock: %1"));
        add(v.otherPClocks, v.favored.isEmpty() ? tr("P-cores: %1") : tr("Other P-cores: %1"),
            v.favored.isEmpty() ? tr("P-core base clock: %1") : tr("Other P-core base clock: %1"));
        add(v.eClocks, tr("E-cores: %1"), tr("E-core base clock: %1"));
        return lines.join(u'\n');
    };
}
CpuPage::~CpuPage() = default;
int CpuPage::requiredWidth(const QFont &normal, const QFont &small, int cpus)
{
    ColumnMetrics m(normal, small, std::max(0, cpus - 1));
    return m.units + 6 + m.cell * std::clamp(cpus, 1, ColumnCap)
        + (cpus > ColumnCap ? QApplication::style()->pixelMetric(QStyle::PM_ScrollBarExtent) : 0);
}
void CpuPage::setView(const CpuPageView &view)
{
    // The mockup supplies its own snapshot and history.
    d->preview = true;
    d->graph->useViewHistory();
    applyView(view, true);
}
void CpuPage::setSampleView(CpuPageView view, bool refreshPlot, bool retainSpeed)
{
    if (retainSpeed) {
        view.speedMHz = d->v.speedMHz;
        view.plainMeanMHz = d->v.plainMeanMHz;
        view.busiest = d->v.busiest;
        view.fastest = d->v.fastest;
        view.noClocks = d->v.noClocks;
        view.idleMean = d->v.idleMean;
    }
    if (!d->preview)
        applyView(view, refreshPlot);
}
void CpuPage::setCoreColumns(QList<CpuColumn> columns)
{
    d->v.cpus = std::move(columns);
    d->coresDirty = true;
    if (isVisible() && showingLiveCores())
        refreshVisibleGraph();
}
bool CpuPage::showingLiveCores() const
{
    return !d->preview && d->views->currentIndex() == 1;
}
void CpuPage::applyView(const CpuPageView &view, bool refreshPlot)
{
    d->plotDirty |= refreshPlot || d->v.pCapacity != view.pCapacity || d->v.usage != view.usage;
    d->coresDirty = true;
    d->v = view;
    d->pending = true;
    if (isVisible())
        apply();
}
void CpuPage::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (d->pending)
        apply();
}
void CpuPage::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (d
        && (e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange
            || e->type() == QEvent::PaletteChange || e->type() == QEvent::LocaleChange)) {
        d->pending = true;
        d->appearanceDirty = true;
        d->plotDirty = true;
        d->coresDirty = true;
        if (isVisible())
            apply();
    }
}
void CpuPage::apply()
{
    const auto &v = d->v;
    d->pending = false;
    if (d->appearanceDirty) {
        d->appearanceDirty = false;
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
        legendColor(d->legendEMark, efficiencyColor(activeHighlight));
        d->large = font();
        if (d->large.pointSizeF() > 0)
            d->large.setPointSizeF(d->large.pointSizeF() + 2);
        else
            d->large.setPixelSize(d->large.pixelSize() + 3);
    }
    const auto placeholder = v.reading ? tr("Reading…") : dash;
    d->processor->sync(v.processor.isEmpty() ? placeholder : v.processor);
    const bool hybrid = v.pCapacity.has_value();
    for (auto *label : { d->legendPMark, d->legendP, d->legendEMark, d->legendE })
        label->setVisible(hybrid);
    auto &labels = d->values;
    for (int i = 0; i < 4; ++i) {
        const bool unavailable = (i == 3 && !v.powerReason.isEmpty()) || (i == 2 && !v.temperatureReason.isEmpty())
            || (i == 1 && v.noClocks);
        const auto chosen = unavailable ? font() : d->large;
        if (labels[i]->font() != chosen)
            labels[i]->setFont(chosen);
    }
    labels[0]->sync(value(v.usage, 1, u"%"_s));
    labels[1]->sync(v.speedMHz ? ghz(*v.speedMHz, 2) : v.noClocks ? tr("Unavailable") : dash);
    auto temp = v.hottestCore;
    if (!v.packages.isEmpty())
        temp = std::max_element(v.packages.cbegin(), v.packages.cend(), [](auto a, auto b) {
            return a.celsius < b.celsius;
        })->celsius;
    labels[2]->sync(v.temperatureReason.isEmpty() ? value(temp, 0, u" °C"_s) : tr("Unavailable"));
    labels[3]->sync(
        v.powerReason.isEmpty() ? value(v.watts, 1, u" W"_s) : tr("Unavailable (%1)").arg(v.powerReason));
    auto count = [](std::optional<int> n) { return n ? QLocale().toString(*n) : dash; };
    QString cores = count(v.cores);
    if (v.pCores && v.eCores)
        cores += tr(" (%1 P + %2 E)").arg(count(v.pCores), count(v.eCores));
    labels[4]->sync(cores);
    labels[5]->sync(count(v.threads));
    labels[6]->sync((v.favored.size() == 1 ? tr("CPU %1") : tr("CPUs %1")).arg(cpuList(v.favored)));
    labels[6]->setVisible(!v.favored.isEmpty());
    d->captions[6]->setVisible(!v.favored.isEmpty());
    QStringList clocks;
    const auto maxP = std::max(v.favoredPClocks.maxMHz, v.otherPClocks.maxMHz);
    if (maxP)
        clocks << tr("%1 P").arg(ghz(*maxP, 1));
    if (v.eClocks.maxMHz)
        clocks << tr("%1 E").arg(ghz(*v.eClocks.maxMHz, 1));
    if (v.plainClocks.maxMHz)
        clocks << ghz(*v.plainClocks.maxMHz, 1);
    labels[7]->sync(clocks.join(tr(" · ")));
    labels[7]->setVisible(!clocks.isEmpty());
    d->captions[7]->setVisible(!clocks.isEmpty());
    labels[8]->sync(v.load
            ? tr("%1 · %2 · %3").arg(number((*v.load)[0], 2), number((*v.load)[1], 2), number((*v.load)[2], 2))
            : dash);
    if (v.reading) {
        for (auto *label : labels)
            label->sync(placeholder);
    }
    d->processor->hover.refresh(d->processor);
    for (auto *label : labels)
        label->hover.refresh(label);
    refreshVisibleGraph();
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
