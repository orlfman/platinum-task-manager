// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpupage.h"
#include "ui/graphhover_p.h"
#include "ui/memorysize_p.h"
#include "ui/temperaturecolors_p.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QSignalBlocker>

using namespace Qt::StringLiterals;
namespace About
{
namespace
{
using V = GpuValueState;
using S = GpuState;
constexpr auto span = GpuHistory::SpanMs;
const auto dash = u"—"_s;

bool valid(V state) { return state == V::Fresh || state == V::Kept; }

QString reason(GpuFailure e)
{
    switch (e.reason) {
    case GpuError::Denied: return GpuPage::tr("Access denied");
    case GpuError::Invalid:
    case GpuError::TooLong: return GpuPage::tr("Invalid reading");
    case GpuError::Identity: return GpuPage::tr("Couldn't identify the card");
    case GpuError::None: return {};
    default: return GpuPage::tr("Couldn't read it");
    }
}

QString percent(quint64 n, const QLocale &loc) { return loc.toString(n) + loc.percent(); }

QString plainTooltip(const QString &text)
{
    if (text.isEmpty())
        return {};
    return u"<qt>"_s + text.toHtmlEscaped().replace(u'\n', u"<br>"_s) + u"</qt>"_s;
}
}
class GpuPage::DetailLabel final : public QLabel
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
        auto tooltip = m_tip;
        if (visible != m_full)
            tooltip = plainTooltip(m_tip.isEmpty() ? m_full : m_full + u'\n' + m_tip);
        if (m_tooltip != tooltip) {
            m_tooltip = tooltip;
            setToolTip(tooltip);
        }
    }

    QString m_full, m_tip, m_tooltip;
    int m_fullWidth = -1;
};

const GpuPoint *gpuPointAt(const GpuHistory &h, qint64 end, qint64 time)
{
    int lo = 0, hi = h.size();
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (h[mid].timeMs < time)
            lo = mid + 1;
        else
            hi = mid;
    }
    auto *left = lo && h[lo - 1].timeMs > end - span ? &h[lo - 1] : nullptr;
    auto *right = lo < h.size() && h[lo].timeMs > end - span && h[lo].timeMs <= end ? &h[lo] : nullptr;
    // An on-time quiet window joins the two real samples across its full width.
    const bool joined = left && right && !right->breakBefore;
    if (left && right) {
        const auto a = time - left->timeMs, b = right->timeMs - time;
        if (a == b && !joined)
            return nullptr;
        if (a < b)
            right = nullptr;
        else
            left = nullptr;
    }
    const auto *p = left ? left : right;
    return p && (joined || 5 * std::abs(time - p->timeMs) <= 3 * p->cadenceMs) ? p : nullptr;
}

class GpuPage::Graph final : public QWidget
{
public:
    Graph(GpuPage *page, int index) : owner(page), series(index)
    {
        line.reserve(GpuHistory::Capacity + 2);
        setObjectName(QStringLiteral("gpuPlot%1").arg(index));
    }

    void mark(int x)
    {
        if (marker == x)
            return;
        if (marker >= 0)
            update(marker - 1, 0, 3, height());
        marker = x;
        if (marker >= 0)
            update(marker - 1, 0, 3, height());
    }

    int position(qint64 time) const
    {
        return qRound((1. - double(owner->m_cards[owner->selected()].end - time) / span) * (width() - 1));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (owner->selected() < 0)
            return;
        const auto &card = owner->m_cards[owner->selected()];
        const int w = width() - 1, h = height() - 1;
        QPainter p(this);
        const QColor grid = palette().color(QPalette::Mid);
        const auto accent = palette().color(QPalette::Highlight);
        const qreal edge = 1 / devicePixelRatioF();
        p.fillRect(QRectF(0,0,width(),edge), grid);
        p.fillRect(QRectF(0,height()-edge,width(),edge), grid);
        p.fillRect(QRectF(0,0,edge,height()), grid);
        p.fillRect(QRectF(width()-edge,0,edge,height()), grid);
        p.setPen(grid);
        for (int i : {1,2,3})
            p.drawLine(0, qRound(h * i / 4.), w, qRound(h * i / 4.));
        const double scale = series == Memory ? card.total : 100;
        p.setPen(accent);
        auto flush = [&] {
            if (line.isEmpty())
                return;
            if (line.size() == 1)
                p.drawPoint(line.first());
            else {
                QColor fill = accent;
                fill.setAlpha(55);
                line << QPointF(line.last().x(), h) << QPointF(line.first().x(), h);
                p.setPen(Qt::NoPen);
                p.setBrush(fill);
                p.drawPolygon(line);
                line.resize(line.size() - 2);
                p.setPen(accent);
                p.drawPolyline(line);
            }
            line.clear();
        };
        for (int i = 0; scale && i < card.history.size(); ++i) {
            const auto &point = card.history[i];
            if (point.timeMs <= card.end - span)
                continue;
            if (point.breakBefore || point.breaks[series])
                flush();
            if (point.values[series])
                line.append(QPointF(position(point.timeMs), h * (1 - std::min(1., *point.values[series] / scale))));
        }
        flush();
        if (marker >= 0) {
            p.setPen(palette().color(QPalette::Text));
            p.drawLine(marker, 0, marker, h);
        }
    }

    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::ToolTip) {
            owner->hover(this, static_cast<QHelpEvent *>(e)->pos());
            return true;
        }
        if (owner->m_source == this && (e->type() == QEvent::Leave || e->type() == QEvent::Hide
                                       || e->type() == QEvent::MouseButtonPress))
            owner->clearHover();
        if (e->type() == QEvent::Resize)
            owner->refreshHover();
        return QWidget::event(e);
    }

private:
    GpuPage *owner;
    int series;
    int marker = -1;
    QPolygonF line;
};

GpuPage::GpuPage(QWidget *parent) : QWidget(parent)
{
    setObjectName(u"gpuPage"_s);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    m_empty = new QLabel;
    m_empty->setAlignment(Qt::AlignCenter);
    outer->addWidget(m_empty);
    m_content = new QWidget;
    outer->addWidget(m_content);
    m_content->hide();
    auto *v = new QVBoxLayout(m_content);
    v->setContentsMargins(0,0,0,0);
    v->setSpacing(1);
    m_switcher = new QComboBox;
    m_switcher->setObjectName(u"gpuCard"_s);
    m_switcher->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    v->addWidget(m_switcher);
    auto *heading = new QHBoxLayout;
    heading->addWidget(m_title = new QLabel);
    heading->addWidget(m_name = new DetailLabel(Qt::AlignRight | Qt::AlignVCenter), 1);
    m_name->setObjectName(u"gpuName"_s);
    v->addLayout(heading);
    m_message = new QLabel;
    m_message->setWordWrap(true);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    v->addWidget(m_message, 1);

    auto *plots = m_plots = new QGridLayout;
    plots->setVerticalSpacing(0);
    plots->setHorizontalSpacing(12);
    for (int i = 0; i < 3; ++i) {
        auto *box = new QWidget;
        auto *layout = new QGridLayout(box);
        layout->setContentsMargins(0,0,0,0);
        layout->setVerticalSpacing(0);
        layout->addWidget(m_titles[i] = new QLabel, 0, 0);
        m_titles[i]->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(m_scales[i] = new QLabel, 0, 1, Qt::AlignRight);
        layout->addWidget(m_graphs[i] = new Graph(this, i), 1, 0, 1, 2);
        layout->setRowStretch(1, 1);
        plots->addWidget(box, i == Memory, i == Video, 1, i == Memory ? 2 : 1);
    }
    plots->setColumnStretch(0, 1);
    plots->setColumnStretch(1, 1);
    for (int i : {0,1})
        plots->setRowStretch(i, 1);
    plots->addWidget(m_caption = new QLabel, 2, 0, 1, 2);
    v->addLayout(plots);

    auto *columns = new QHBoxLayout;
    columns->setSpacing(12);
    auto *large = m_large = new QGridLayout;
    auto *small = new QGridLayout;
    for (auto *grid : {large, small}) {
        grid->setVerticalSpacing(1);
        grid->setHorizontalSpacing(8);
        if (grid == small)
            grid->setAlignment(Qt::AlignTop);
        grid->setColumnStretch(0, 1);
        grid->setColumnStretch(1, 1);
    }
    columns->addLayout(large, 3);
    columns->addLayout(small, 2);
    v->addLayout(columns);
    constexpr std::array names{"Usage","Video","Memory","Power","Temperature","Clock","Status",
                               "Hotspot","MemoryTemp","MemoryClock","Shared","Fan","Driver"};
    for (int i = 0; i < Count; ++i) {
        auto *caption = m_labels[i] = new DetailLabel;
        auto *value = m_values[i] = i < Status ? new QLabel : new DetailLabel;
        value->setTextFormat(Qt::PlainText);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        value->setObjectName(u"gpu"_s + QLatin1StringView(names[i]));
        caption->setObjectName(value->objectName() + u"Caption"_s);
        if (i < Status) {
            value->setWordWrap(true);
            large->addWidget(caption, i / 2 * 2, i % 2);
            large->addWidget(value, i / 2 * 2 + 1, i % 2);
        } else {
            small->addWidget(caption, i - Status, 0);
            small->addWidget(value, i - Status, 1);
        }
    }
    connect(m_switcher, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0 || index == m_selected)
            return;
        stop();
        m_selected = index;
        captions();
        display();
        Q_EMIT cardChanged();
    });
    fonts();
    translate();
}

GpuPage::~GpuPage()
{
    clearHover();
    delete m_content; // Graph hide events still need their owner.
}

void GpuPage::Card::initialize(const GpuInfo &gpu)
{
    info = gpu;
    intel = info.driver == u"i915" || info.driver == u"xe";
    if (intel) {
        // Also applies before the first sample, e.g. switching while paused.
        choice.source = gpu.driver == u"i915" ? IntelSource::Whole : IntelSource::Apps;
        sample.source = choice.source;
        hideMemory = true;
        for (auto field : {Memory, Power, Temperature, Hotspot, MemoryTemp, MemoryClock, Fan})
            absent.set(field);
    }
}

void GpuPage::setCards(const QList<GpuInfo> &cards)
{
    stop();
    prepareCards(cards);
    showCards();
}

void GpuPage::prepareCards(const QList<GpuInfo> &cards)
{
    m_cards.clear();
    m_cards.resize(cards.size());
    for (int i = 0; i < cards.size(); ++i)
        m_cards[i].initialize(cards[i]);
    m_selected = cards.isEmpty() ? -1 : 0;
}

void GpuPage::showCards()
{
    m_known = true;
    m_empty->setVisible(m_cards.empty());
    m_content->setVisible(!m_cards.empty());
    translate();
}

const GpuInfo *GpuPage::intelCard() const
{
    return m_selected >= 0 && m_cards[m_selected].intel ? &m_cards[m_selected].info : nullptr;
}

void GpuPage::choose(IntelSource source, bool failed)
{
    auto &choice = m_cards[m_selected].choice;
    choice.source = source;
    choice.failed = failed;
}

void GpuPage::applyChoice()
{
    if (!intelCard())
        return;
    auto &c = m_cards[m_selected];
    if (c.sample.source == c.choice.source)
        return;
    clearHover();
    Card next;
    next.initialize(c.info);
    next.choice = c.choice;
    next.sample.source = c.choice.source;
    next.displayedHelperFailure = c.choice.failed;
    c = std::move(next);
    captions();
    display();
}

bool GpuPage::canRecord() const
{
    if (m_selected < 0)
        return false;
    const auto &c = m_cards[m_selected];
    return c.info.driver == u"amdgpu"
        || (c.info.driver == u"i915" && c.choice.source == IntelSource::Whole);
}

void GpuPage::stop(bool keepRecording)
{
    clearHover();
    if (!keepRecording && m_selected >= 0)
        m_cards[m_selected].pending = true;
}

void GpuPage::apply(const GpuSnapshot &s, int cadence, bool historyOnly)
{
    if (m_selected < 0 || s.index != m_selected)
        return;
    auto &c = m_cards[m_selected];
    const bool displayedHelperFailure = c.choice.failed && s.source == IntelSource::Apps;
    const bool changed = c.intel && (c.sample.source != s.source || c.choice.missing != s.helperPath.isEmpty()
        || c.displayedHelperFailure != displayedHelperFailure);
    if (historyOnly && c.intel && s.helperPath.isEmpty()) {
        c.choice = {IntelSource::Apps, true, false};
        applyChoice();
        return;
    }
    if ((c.generation && *c.generation != s.generation) || (c.sampled && c.sample.source != s.source)) {
        clearHover();
        Card next;
        next.initialize(c.info);
        next.choice = c.choice;
        next.sample.source = s.source;
        c = std::move(next);
    }
    c.generation = s.generation;
    if (historyOnly && (s.state == S::Unavailable || s.state == S::Gone)) {
        c.pending = true;
        return; // No recording. Leave the end of the graph in place.
    }
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(s.time.boottime).count();
    // Quiet advances the clock but leaves the last point and any pending break intact.
    // Only the first result after a change can span the previous interval.
    const auto spacing = std::max<qint64>(cadence, s.spacingMs);
    const auto allowed = std::max(c.cadenceMs, spacing);
    c.pending |= s.crossedSuspend || now < c.end || now - c.end > 3 * allowed / 2;
    c.cadenceMs = spacing;
    c.end = now;
    const bool point = (c.intel || c.info.driver == u"amdgpu") && (s.state == S::Active || s.state == S::Asleep);
    if (!historyOnly) {
        c.sampled = true;
        c.sample = s;
        if (c.intel) {
            c.choice.source = s.source;
            c.choice.missing = s.helperPath.isEmpty();
            c.displayedHelperFailure = displayedHelperFailure;
            if (changed)
                captions();
        }
        if (point) {
            const std::array fields{s.usagePercent.state, s.videoPercent.state, s.dedicatedUsed.state,
                s.powerUw.state, s.edge.state, s.gpuHz.state, V::NoReading, s.junction.state,
                s.memory.state, s.memoryHz.state, s.sharedUsed.state, s.fanRpm.state};
            for (size_t i = 0; i < fields.size(); ++i)
                if (fields[i] == V::Absent)
                    c.absent.set(i);
            c.hideMemory |= s.dedicatedTotal.state == V::Absent;
            if (s.dedicatedTotal.state == V::Fresh)
                c.total = s.dedicatedTotal.value;
        }
    }
    if (point) {
        GpuPoint p{now, spacing, c.pending, {}, {}};
        const std::array values{s.usagePercent, s.videoPercent, s.dedicatedUsed};
        for (int i = 0; i < 3; ++i) {
            if (values[i].state == V::Fresh && !(i == Memory && c.hideMemory) && !(i == Video && c.absent[Video]))
                p.values[i] = values[i].value;
            else
                p.breaks.set(i);
        }
        if (!p.breaks.all()) {
            c.history.append(p);
            c.pending = false;
        } else
            c.pending = true;
    } else if (s.state != S::Quiet)
        c.pending = true;
    if (!historyOnly)
        display();
}

void GpuPage::fonts()
{
    auto large = font();
    if (large.pointSizeF() > 0)
        large.setPointSizeF(large.pointSizeF() + 2);
    else
        large.setPixelSize(large.pixelSize() + 3);
    for (int i = 0; i < Status; ++i)
        m_values[i]->setFont(large);
    for (auto *graph : m_graphs)
        graph->setMinimumHeight(fontMetrics().lineSpacing() * 3);
    const auto colors = temperatureColors(palette(), KColorScheme::Window, QPalette::WindowText, QPalette::Window);
    for (int i : {0, 1})
        for (auto group : temperatureGroups)
            m_hot[i].setColor(group, QPalette::WindowText, colors[group][i]);
}

void GpuPage::translate()
{
    const QSignalBlocker block(m_switcher);
    m_switcher->setAccessibleName(tr("Graphics card"));
    m_switcher->clear();
    for (const auto &c : m_cards) {
        const int i = m_switcher->count();
        m_switcher->addItem(tr("GPU %1").arg(locale().toString(i + 1)));
        m_switcher->setItemData(i, plainTooltip(c.info.name), Qt::ToolTipRole);
    }
    m_switcher->setCurrentIndex(m_selected);
    m_switcher->setVisible(m_cards.size() > 1);
    m_empty->setText(m_known ? tr("No graphics cards found") : QString());
    m_title->setText(tr("GPU"));
    m_caption->setText(tr("Last 2 minutes"));
    m_message->setText(tr("Live readings aren't supported for this card yet"));
    captions();
    display();
}

void GpuPage::captions()
{
    const bool intel = m_selected >= 0 && m_cards[m_selected].intel;
    if (intel != m_intelLayout) {
        m_intelLayout = intel;
        m_large->removeWidget(m_labels[Clock]);
        m_large->removeWidget(m_values[Clock]);
        m_large->addWidget(m_labels[Clock], intel ? 2 : 4, intel ? 0 : 1);
        m_large->addWidget(m_values[Clock], intel ? 3 : 5, intel ? 0 : 1);
    }
    const bool whole = intel && m_cards[m_selected].sample.source == IntelSource::Whole;
    const std::array captions{intel && !whole ? tr("App usage") : tr("Usage"), tr("Video engine"), tr("Memory"), tr("Power"), tr("Temperature"),
        tr("GPU clock"), tr("Status"), tr("Hot spot"), tr("Memory temperature"), tr("Memory clock"),
        tr("Shared memory"), tr("Fan"), tr("Driver")};
    for (int i = 0; i < Count; ++i)
        m_labels[i]->sync(captions[i]);
    for (int i = 0; i < 3; ++i) {
        m_titles[i]->setText(captions[i]);
        m_graphs[i]->setAccessibleName(captions[i]);
        if (i != Memory)
            m_scales[i]->setText(percent(100, locale()));
    }
    auto tip = whole ? tr("The whole card, read by KDE's helper. Compute work isn't included.")
                     : intel ? tr("Added up from the apps Platinum Task Manager can read. The desktop itself isn't included.") : QString();
    if (intel && !whole) {
        const auto &c = m_cards[m_selected];
        if (c.displayedHelperFailure)
            tip += u'\n' + tr("KDE's helper stopped working. You can pick Whole card again in the Settings menu.");
        else if (c.choice.missing && c.info.driver == u"i915")
            tip += u'\n' + tr("KDE's helper isn't installed, so the whole card can't be shown.");
    }
    m_titles[Usage]->setToolTip(tip);
    m_labels[Usage]->sync(captions[Usage], tip);
    m_sharedTip = intel ? tr("Approximate. Memory that apps share can count more than once.") : QString();
    if (whole)
        m_sharedTip += u' ' + tr("Updates every 10 seconds.");
    m_labels[Shared]->sync(captions[Shared], m_sharedTip);
    m_videoEngines = 0;
    m_titles[Video]->setToolTip({});
}

void GpuPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    switch (event->type()) {
    case QEvent::LanguageChange:
    case QEvent::LocaleChange:
        translate();
        break;
    case QEvent::PaletteChange:
    case QEvent::FontChange:
    case QEvent::StyleChange:
        fonts();
        display();
        break;
    default: break;
    }
}

void GpuPage::row(Field field, const QString &text, const QString &tip)
{
    auto *label = m_values[field];
    if (field >= Status) {
        static_cast<DetailLabel *>(label)->sync(text, tip);
        return;
    }
    if (label->text() != text)
        label->setText(text);
    if (label->toolTip() != tip)
        label->setToolTip(tip);
}

void GpuPage::display()
{
    if (m_selected < 0)
        return;
    const auto &c = m_cards[m_selected];
    const auto &s = c.sample;
    const auto loc = locale();
    const bool live = (c.intel || c.info.driver == u"amdgpu") && (!c.sampled || s.state != S::Unsupported);
    m_name->sync(c.info.name);
    const auto tip = m_switcher->currentData(Qt::ToolTipRole).toString();
    if (m_switcher->toolTip() != tip)
        m_switcher->setToolTip(tip);
    if (m_message->isHidden() != live) {
        m_message->setVisible(!live);
        static_cast<QVBoxLayout *>(m_content->layout())->setStretchFactor(m_plots, live);
    }
    m_caption->setVisible(live);
    QString status;
    if (c.sampled) {
        switch (s.state) {
        case S::Asleep: status = tr("Asleep"); break;
        case S::Gone: status = tr("Gone"); break;
        case S::Unavailable: status = tr("Unavailable"); break;
        case S::Quiet:
        case S::Active: if (!live) status = tr("Awake"); break;
        case S::Unsupported: break;
        }
    }
    for (int i = 0; i < Count; ++i) {
        const bool show = i == Driver || (i == Status ? !status.isEmpty() : live && !c.absent[i]);
        m_labels[i]->setVisible(show);
        m_values[i]->setVisible(show);
    }
    row(Driver, c.info.driver.isEmpty() ? dash : c.info.driver);
    row(Status, status, reason(s.failure));
    for (int i = 0; i < 3; ++i) {
        auto *box = m_graphs[i]->parentWidget();
        const bool show = live && !(i == Video && c.absent[Video]) && !(i == Memory && c.hideMemory);
        if (show == box->isHidden()) {
            box->setVisible(show);
            if (i == Video) {
                m_plots->setColumnStretch(1, show);
                m_plots->setHorizontalSpacing(show ? 12 : 0);
            }
            if (i == Memory)
                m_plots->setRowStretch(1, show);
        }
        if (show)
            m_graphs[i]->update();
    }
    if (!live)
        return;
    m_scales[Memory]->setText(c.total ? readableSize(ByteSize{c.total}, loc) : QString());
    const auto size = [&](quint64 bytes) { return readableSize(ByteSize{bytes}, loc); };
    const auto watts = [&](quint64 uw) { return tr("%1 W").arg(loc.toString(qRound64(uw / 1e6))); };
    auto show = [&](Field field, const auto &value, auto format, QString tip = {}) {
        if (value.state == V::Failed) {
            const auto why = reason(value.failure);
            row(field, tr("Unavailable"), tip.isEmpty() ? why : why + u'\n' + tip);
        } else
            row(field, valid(value.state) ? format(value.value) : dash, tip);
    };
    auto pct = [&](auto v) { return percent(v, loc); };
    if (c.intel && m_videoEngines != s.videoEngines) {
        m_videoEngines = s.videoEngines;
        const auto tip = m_videoEngines > 1
            ? tr("Average of the card's %n video engines.", nullptr, m_videoEngines) : QString();
        m_titles[Video]->setToolTip(tip);
        m_labels[Video]->sync(m_titles[Video]->text(), tip);
    }
    show(Usage, s.usagePercent, pct, m_titles[Usage]->toolTip());
    show(Video, s.videoPercent, pct, m_titles[Video]->toolTip());
    show(Memory, s.dedicatedUsed, [&](quint64 bytes) {
        return c.total ? tr("%1 of %2").arg(sizeNumber({bytes}, sizeUnit({c.total}), loc), size(c.total)) : size(bytes);
    }, valid(s.dedicatedUsed.state) ? size(s.dedicatedUsed.value) : QString());
    show(Shared, s.sharedUsed, size, m_sharedTip);
    QString power = tr("On processors with built-in graphics, this includes the processor.");
    if (valid(s.limitUw.state) && s.limitUw.value >= 500000)
        power.prepend((s.defaultLimit ? tr("Default limit %1") : tr("Limit %1")).arg(watts(s.limitUw.value)) + u'\n');
    show(Power, s.powerUw, watts, power);
    auto clock = [&](auto hz) { return tr("%1 MHz").arg(loc.toString(qRound64(hz / 1e6))); };
    show(Clock, s.gpuHz, clock);
    show(MemoryClock, s.memoryHz, clock);
    show(Fan, s.fanRpm, [&](auto rpm) { return rpm ? tr("%1 RPM").arg(loc.toString(rpm)) : tr("Stopped"); });
    auto sensor = [&](Field field, const GpuTemperature &t) {
        const bool ok = valid(t.state);
        const bool hot = ok && t.severity != CpuTemperatureState::Normal;
        const bool critical = t.severity == CpuTemperatureState::Critical;
        auto *label = m_values[field];
        const auto description = hot ? (critical ? tr("Critical") : tr("High")) : QString();
        if (label->accessibleDescription() != description)
            label->setAccessibleDescription(description);
        if (hot)
            label->setPalette(m_hot[critical]);
        else if (label->testAttribute(Qt::WA_SetPalette))
            label->setPalette({});
        QString tip;
        if (ok) {
            using Source = CpuTemperatureLimitSource;
            const auto &limits = t.limits;
            tip = limits.source == Source::Default ? tr("Limits not reported by this card. Using default limits of %1 °C and %2 °C")
                : limits.source == Source::Derived ? tr("High %1 °C (derived) · critical %2 °C")
                : tr("High %1 °C · critical %2 °C");
            tip = tip.arg(loc.toString(limits.highCelsius), loc.toString(limits.criticalCelsius));
            if (hot)
                tip.prepend(critical ? tr("Critical\n") : tr("High\n"));
        }
        show(field, t, [&](int temp) { return tr("%1 °C").arg(loc.toString(temp)); }, tip);
    };
    sensor(Temperature, s.edge);
    sensor(Hotspot, s.junction);
    sensor(MemoryTemp, s.memory);
    refreshHover();
}

void GpuPage::clearHover()
{
    if (!m_source)
        return;
    m_source = nullptr;
    if (m_tip)
        m_tip->removeEventFilter(this);
    disconnect(m_destroyed);
    m_tip.clear();
    for (auto *graph : m_graphs)
        graph->mark(-1);
    if (QToolTip::isVisible() && QToolTip::text() == m_text)
        QToolTip::hideText();
    m_text.clear();
}

bool GpuPage::eventFilter(QObject *object, QEvent *event)
{
    // Qt can reuse the visible tooltip for a different widget without a Hide.
    if (object == m_tip && (event->type() == QEvent::Hide || QToolTip::text() != m_text))
        clearHover();
    return QWidget::eventFilter(object, event);
}

void GpuPage::refreshHover()
{
    if (!m_source)
        return;
    if (!QToolTip::isVisible() || QToolTip::text() != m_text || !m_source->isVisible())
        clearHover();
    else
        hover(m_source, m_pos);
}

void GpuPage::hover(Graph *graph, QPoint pos)
{
    if (m_selected < 0 || graph->width() < 2)
        return;
    const auto &c = m_cards[m_selected];
    const auto time = c.end - span + qRound64(double(pos.x()) * span / (graph->width() - 1));
    const auto *point = gpuPointAt(c.history, c.end, time);
    if (!point) {
        clearHover();
        return;
    }
    m_source = graph;
    m_pos = pos;
    QString text = tr("%1 s ago").arg(historyPointAge(c.end, *point, locale()));
    for (int i = 0; i < 3; ++i) {
        if (!m_graphs[i]->isVisible())
            continue;
        m_graphs[i]->mark(m_graphs[i]->position(point->timeMs));
        const auto &v = point->values[i];
        const auto value = !v ? dash : i == Memory ? readableSize(ByteSize{*v}, locale()) : percent(*v, locale());
        text += u'\n' + tr("%1: %2").arg(m_titles[i]->text(), value);
    }
    if (m_tip && text == m_text)
        return;
    if (m_tip)
        m_tip->removeEventFilter(this);
    disconnect(m_destroyed);
    m_tip.clear();
    m_text = text;
    QToolTip::showText(graph->mapToGlobal(pos), text, graph);
    for (auto *w : QApplication::topLevelWidgets()) {
        if (w->windowType() == Qt::ToolTip && w->isVisible()) {
            m_tip = w;
            w->installEventFilter(this);
            m_destroyed = connect(w, &QObject::destroyed, this, &GpuPage::clearHover);
            return;
        }
    }
    clearHover();
}
}
