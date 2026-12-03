#include "cpupage.h"

#include <QButtonGroup>
#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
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
constexpr qint64 SpanMs = 120000;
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
    bool valid(const CpuPoint &p) const { return p.p && (!v.pCapacity || p.e); }
    QString tip(QPoint pos) const;

public:
    explicit CpuGraph(const CpuPageView &view)
        : v(view)
    {
        setObjectName(u"cpuGraph"_s);
        setAccessibleName(tr("CPU usage over 2 minutes"));
        colors();
    }
    void sync();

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
    const auto &points = v.history;
    auto it = std::lower_bound(
        points.cbegin(), points.cend(), t, [](const CpuPoint &pt, qint64 stamp) { return pt.timeMs < stamp; });
    if (it != points.cbegin() && (it == points.cend() || t - (it - 1)->timeMs < it->timeMs - t))
        --it;
    if (it == points.cend() || !valid(*it) || std::abs(it->timeMs - t) > 1200 || end - it->timeMs > SpanMs
        || it->timeMs > end)
        return { };
    const double e = v.pCapacity ? *it->e : 0.;
    QString text = tr("%1 s ago: %2%")
                       .arg(QLocale().toString(qRound64((end - it->timeMs) / 1000.)), number(*it->p + e, 1));
    if (v.pCapacity)
        text += tr(" (P-cores %1%, E-cores %2%)").arg(number(*it->p, 1), number(e, 1));
    return text;
}
void CpuGraph::sync()
{
    poly.reserve(2 * v.history.size() + 2);
    end = v.endTimeMs.value_or(v.history.isEmpty() ? 0 : v.history.last().timeMs);
    std::optional<double> low, high;
    const CpuPoint *last = nullptr;
    for (const auto &pt : v.history) {
        if (pt.timeMs > end || end - pt.timeMs > SpanMs)
            continue;
        last = &pt;
        if (!valid(pt))
            continue;
        double total = *pt.p + (v.pCapacity ? *pt.e : 0.);
        low = std::min(low.value_or(total), total);
        high = std::max(high.value_or(total), total);
    }
    QString description = tr("Current %1").arg(value(v.usage, 1, u"%"_s));
    if (v.pCapacity && last && valid(*last))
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
    const auto &pts = v.history;
    for (qsizetype i = 0; i < pts.size();) {
        if (!valid(pts[i]) || pts[i].timeMs < end - SpanMs || pts[i].timeMs > end) {
            ++i;
            continue;
        }
        qsizetype begin = i++;
        while (i < pts.size() && valid(pts[i]) && !pts[i].breakBefore && pts[i].timeMs <= end)
            ++i;
        auto edge = [&](qsizetype j, bool total) {
            return QPointF(x(pts[j].timeMs), y(*pts[j].p + (total && v.pCapacity ? *pts[j].e : 0.)));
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
        if (v.pCapacity) {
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
class CpuCoresView final : public QAbstractScrollArea
{
    Q_OBJECT
    Q_PROPERTY(bool numberRowsVisible READ numberRowsVisible)
    Q_PROPERTY(int columnsPerRow READ columnsPerRow)
    Q_PROPERTY(int barHeight READ currentBarHeight)
    const QStringList titles = { tr("CPUs"), tr("P-cores"), tr("E-cores") };
    const QStringList units = { u"%"_s, u"GHz"_s, u"°C"_s };
    struct Cell {
        CpuColumn data;
        QString id, usage, clock, temp;
    };
    QList<Cell> cells;
    QFont small = smallFont();
    int maxCpuId = 31;
    ColumnMetrics metrics { font(), small, maxCpuId };
    QColor pColor, eColor;
    Hover hover;
    int columns = 1, rowHeight = 1, barHeight = 1;
    bool numbers = true;
    int scrollWidth = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    static constexpr int Gap = 6;
    int yAt(int i) const { return (i / columns) * rowHeight - verticalScrollBar()->value(); }
    std::array<int, ColumnCap + 1> edges { };
    int xAt(int col) const { return edges[col]; }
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
            if (cpu.online) {
                row += tr(", usage %1, clock %2, temperature %3")
                           .arg(value(cpu.usage, 1, u"%"_s), cpu.clockMHz ? mhz(*cpu.clockMHz) : dash,
                               value(cpu.temperature, 0, u" °C"_s));
            } else
                row += tr(", offline");
            rows.append(row);
        }
        return rows.join(u'\n');
    }
    bool numberRowsVisible() const { return numbers; }
    int columnsPerRow() const { return columns; }
    int currentBarHeight() const { return barHeight; }
    CpuCoresView()
    {
        setObjectName(u"cpuCores"_s);
        setAccessibleName(tr("Per core CPU usage, clock and temperature"));
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        pColor = palette().color(QPalette::Active, QPalette::Highlight);
        eColor = efficiencyColor(pColor);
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
        }
        if (e->type() == QEvent::StyleChange) {
            scrollWidth = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
            geometry();
        }
        if (e->type() == QEvent::PaletteChange) {
            pColor = palette().color(QPalette::Active, QPalette::Highlight);
            eColor = efficiencyColor(pColor);
        }
        QAbstractScrollArea::changeEvent(e);
    }
    bool viewportEvent(QEvent *e) override
    {
        if (hover.handle(viewport(), e, [this](QPoint pos) { return tip(pos); }))
            return true;
        return QAbstractScrollArea::viewportEvent(e);
    }
    void scrollContentsBy(int, int) override { viewport()->update(); }
};
void CpuCoresView::sync(const CpuPageView &view)
{
    const auto previousCount = cells.size();
    cells.clear();
    cells.reserve(view.cpus.size());
    int highestCpu = 0;
    for (const auto &cpu : view.cpus) {
        highestCpu = std::max(highestCpu, cpu.cpu);
        Cell c { cpu, QLocale().toString(cpu.cpu), dash, dash, dash };
        if (cpu.favored)
            c.id += u'•';
        if (cpu.online) {
            c.usage = value(cpu.usage, 0, { });
            c.temp = value(cpu.temperature, 0, { });
            if (cpu.clockMHz)
                c.clock = number(*cpu.clockMHz / 1000., 1);
        }
        cells.append(std::move(c));
    }
    std::sort(cells.begin(), cells.end(), [](const Cell &a, const Cell &b) {
        auto key = [](const CpuColumn &d) { return std::tuple(d.type, d.package, d.core, d.sibling, d.cpu); };
        return key(a.data) < key(b.data);
    });
    const CpuColumn *previous = nullptr;
    for (auto &c : cells) {
        if (!c.data.online)
            continue;
        if (previous && previous->package == c.data.package && previous->core == c.data.core
            && previous->type == c.data.type)
            c.temp = u"–"_s;
        previous = &c.data;
    }
    bool geometryChanged = previousCount != cells.size();
    if (!cells.isEmpty() && highestCpu != maxCpuId) {
        maxCpuId = highestCpu;
        metrics = ColumnMetrics(font(), small, maxCpuId);
        geometryChanged = true;
    }
    if (geometryChanged)
        geometry();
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
    auto labelHeight = [&] { return 2 * metrics.normalHeight + (numbers ? 3 * metrics.smallHeight : 0); };
    auto minRowHeight = [&] {
        return labelHeight() + (rowCount() > 1 ? 2 * metrics.normalHeight : 10) + 2;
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
    const auto &d = cells[i].data;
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
    if (!d.online)
        return text + tr("\nOffline");
    text += tr("\nUsage: %1").arg(value(d.usage, 1, u"%"_s));
    text += tr("\nClock: %1").arg(d.clockMHz ? mhz(*d.clockMHz) : tr("unavailable (no clock reading)"));
    if (d.maxMHz)
        text += tr(" (max %1)").arg(mhz(*d.maxMHz));
    if (d.temperature) {
        text += tr("\nTemperature: %1 (package %2, core %3)")
                    .arg(value(d.temperature, 0, u" °C"_s), QLocale().toString(d.package), QLocale().toString(d.core));
    } else {
        text += tr("\nTemperature: unavailable (no coretemp sensor)");
    }
    return text;
}
void CpuCoresView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    if (cells.isEmpty()) {
        p.drawText(viewport()->rect(), Qt::AlignCenter, dash);
        return;
    }
    const int nh = metrics.normalHeight, sh = metrics.smallHeight;
    int first = verticalScrollBar()->value() / rowHeight * columns;
    const QColor text = palette().color(QPalette::Text), muted = palette().color(QPalette::PlaceholderText);
    for (int i = first; i < cells.size(); ++i) {
        const int y = yAt(i);
        if (y >= viewport()->height())
            break;
        const auto &c = cells[i];
        int col = i % columns, x = xAt(col), w = xAt(col + 1) - x;
        p.setFont(font());
        p.setPen(text);
        if (!col || cells[i - 1].data.type != c.data.type) {
            int endCol = col + 1;
            while (endCol < columns && i - col + endCol < cells.size()
                   && cells[i - col + endCol].data.type == c.data.type)
                ++endCol;
            if (col) {
                p.setPen(palette().color(QPalette::Mid));
                p.drawLine(x, y, x, y + rowHeight - 1);
                p.setPen(text);
            }
            const int titleX = x + (col ? 4 : 0);
            const int titleW = std::max(0, xAt(endCol) - titleX);
            const QString &title = titles.at(static_cast<int>(c.data.type));
            p.drawText(QRect(titleX, y, titleW, nh), Qt::AlignLeft | Qt::AlignVCenter, title);
        }
        const int barY = y + nh;
        QRect bar(x + 2, barY, std::max(1, w - 3), barHeight);
        p.fillRect(bar, palette().color(QPalette::AlternateBase));
        if (c.data.online && c.data.usage) {
            const int filled = qRound(bar.height() * std::clamp(*c.data.usage, 0., 100.) / 100);
            p.fillRect(QRect(bar.left(), bar.bottom() + 1 - filled, bar.width(), filled),
                c.data.type == CpuType::Efficiency ? eColor : pColor);
        }
        int labelY = barY + barHeight;
        p.setPen(c.data.online ? text : muted);
        p.drawText(QRect(x, labelY, w, nh), Qt::AlignCenter, c.id);
        if (numbers) {
            labelY += nh;
            p.setFont(small);
            const QString *values[] = { &c.usage, &c.clock, &c.temp };
            for (int k = 0; k < 3; ++k) {
                if (!col) {
                    p.setPen(text);
                    p.drawText(QRect(0, labelY, metrics.units, sh), Qt::AlignCenter, units[k]);
                    p.setPen(c.data.online ? text : muted);
                }
                p.drawText(QRect(x, labelY, w, sh), Qt::AlignCenter, *values[k]);
                labelY += sh;
            }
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

struct CpuPage::Contents {
    CpuPageView v;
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
CpuPage::CpuPage(QWidget *parent)
    : QWidget(parent)
    , d(std::make_unique<Contents>())
{
    static const bool accessibilityInstalled = [] {
        QAccessible::installFactory(accessibleCpuWidget);
        return true;
    }();
    Q_UNUSED(accessibilityInstalled);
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
    d->graph = new CpuGraph(d->v);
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
    connect(d->views, &QStackedWidget::currentChanged, this, [this] { refreshVisibleGraph(); });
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
        if (!v.speedMHz)
            return v.noClocks ? tr("Unavailable (no clock readings)") : dash;
        QString tip = mhz(*v.speedMHz)
            + (v.idleMean ? tr("\nPlain mean (no busy CPU)") : tr("\nAverage weighted by CPU busy time"));
        if (v.busiest)
            tip += tr("\nBusiest CPU %1: %2").arg(QLocale().toString(v.busiest->cpu), mhz(v.busiest->mhz));
        if (v.fastest)
            tip += tr("\nFastest CPU %1: %2").arg(QLocale().toString(v.fastest->cpu), mhz(v.fastest->mhz));
        if (v.plainMeanMHz)
            tip += tr("\nPlain mean: %1").arg(mhz(*v.plainMeanMHz));
        return tip;
    };
    d->values[2]->tip = [this] {
        QStringList lines;
        for (const auto &pkg : d->v.packages)
            lines << tr("Package %1: %2 °C").arg(QLocale().toString(pkg.package), number(pkg.celsius, 0));
        if (lines.isEmpty() && d->v.hottestCore)
            lines << tr("Hottest core: %1 °C").arg(number(*d->v.hottestCore, 0));
        return lines.join(u'\n');
    };
    d->values[5]->tip = [this] {
        return d->v.offline.isEmpty() ? QString() : tr("Offline CPUs: %1").arg(cpuList(d->v.offline));
    };
    d->values[6]->tip = [] { return tr("favored core: the scheduler prefers it for the busiest threads"); };
    d->values[7]->tip = [this] {
        const auto &v = d->v;
        QStringList lines;
        if (v.maxMHz) {
            if (!v.favored.isEmpty())
                lines << tr("Favored P-cores: %1").arg(mhz(*v.maxMHz));
            else if (v.maxEMHz)
                lines << tr("P-cores: %1").arg(mhz(*v.maxMHz));
            else
                lines << tr("Maximum: %1").arg(mhz(*v.maxMHz));
        }
        if (v.otherPMHz)
            lines << tr("Other P-cores: %1").arg(mhz(*v.otherPMHz));
        if (v.maxEMHz)
            lines << tr("E-cores: %1").arg(mhz(*v.maxEMHz));
        if (v.basePMHz)
            lines << (v.baseEMHz ? tr("P-core base clock: %1") : tr("Base clock: %1")).arg(mhz(*v.basePMHz));
        if (v.baseEMHz)
            lines << tr("E-core base clock: %1").arg(mhz(*v.baseEMHz));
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
        const int oneRow = 2 * fontMetrics().height() + 3 * QFontMetrics(smallFont()).height() + 12;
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
    d->processor->sync(v.processor.isEmpty() ? dash : v.processor);
    const bool hybrid = v.pCapacity.has_value();
    for (auto *label : { d->legendPMark, d->legendP, d->legendEMark, d->legendE })
        label->setVisible(hybrid);
    auto &labels = d->values;
    for (int i = 0; i < 4; ++i) {
        const auto chosen = (i == 3 && !v.powerReason.isEmpty()) || (i == 1 && v.noClocks) ? font() : d->large;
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
    labels[2]->sync(value(temp, 0, u" °C"_s));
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
    QString clock = v.maxMHz ? ghz(*v.maxMHz, 1) : dash;
    if (v.maxEMHz)
        clock += tr(" P · %1 E").arg(ghz(*v.maxEMHz, 1));
    labels[7]->sync(clock);
    labels[7]->setVisible(!v.noClocks || v.maxMHz.has_value());
    d->captions[7]->setVisible(!v.noClocks || v.maxMHz.has_value());
    labels[8]->sync(v.load
            ? tr("%1 · %2 · %3").arg(number((*v.load)[0], 2), number((*v.load)[1], 2), number((*v.load)[2], 2))
            : dash);
    d->processor->hover.refresh(d->processor);
    for (auto *label : labels)
        label->hover.refresh(label);
    d->plotDirty = true;
    d->coresDirty = true;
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
