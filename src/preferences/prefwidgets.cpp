// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "prefwidgets.h"

#include <KColorScheme>
#include <KIconColors>
#include <KIconLoader>
#include <QAccessibleWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QPainter>
#include <QStyle>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
QColor mix(QColor a, QColor b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

bool paletteChanged(QEvent *event)
{
    return event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange;
}

class AccessibleSwitch final : public QAccessibleWidget
{
public:
    explicit AccessibleSwitch(PreferenceSwitch *button) : QAccessibleWidget(button, QAccessible::CheckBox) {}
    QAccessible::State state() const override
    {
        auto result = QAccessibleWidget::state();
        result.checkable = true;
        result.checked = static_cast<PreferenceSwitch *>(widget())->isChecked();
        return result;
    }
    QStringList actionNames() const override { return {pressAction(), toggleAction(), setFocusAction()}; }
    void doAction(const QString &action) override
    {
        if (action == pressAction() || action == toggleAction())
            static_cast<PreferenceSwitch *>(widget())->click();
        else
            QAccessibleWidget::doAction(action);
    }
};
}

// The layouts ask for the same few heights again and again, and QLabel lays
// out its text each time.
class WrappedLabel final : public QLabel
{
public:
    using QLabel::QLabel;
    int heightForWidth(int width) const override
    {
        if (m_text != text() || m_font != font()) {
            m_text = text();
            m_font = font();
            m_heights = {};
        }
        for (const auto &known : m_heights) {
            if (known.width == width)
                return known.height;
        }
        const int height = QLabel::heightForWidth(width);
        m_heights[m_next] = {width, height};
        m_next = (m_next + 1) % m_heights.size();
        return height;
    }

protected:
    bool event(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Polish:
        case QEvent::StyleChange:
        case QEvent::FontChange:
        case QEvent::ApplicationFontChange:
        case QEvent::ContentsRectChange:
        case QEvent::ScreenChangeInternal:
        case QEvent::DevicePixelRatioChange:
            m_heights = {};
            break;
        default:
            break;
        }
        return QLabel::event(event);
    }

private:
    struct Known { int width = -1, height = 0; };
    mutable std::array<Known, 3> m_heights;
    mutable size_t m_next = 0;
    mutable QString m_text;
    mutable QFont m_font;
};

// Takes the same room before its icon is loaded, because the window is sized
// for both tabs. An empty QLabel is as high as a line of text.
class IconLabel final : public QLabel
{
public:
    explicit IconLabel(QSize size) : m_size(size) {}
    QSize sizeHint() const override { return m_size; }
    QSize minimumSizeHint() const override { return m_size; }

private:
    QSize m_size;
};

static QLabel *iconLabel(const QString &name, int width, int height)
{
    auto *label = new IconLabel({width, height});
    label->setObjectName(name);
    label->setFixedWidth(width);
    return label;
}

PreferenceIcons::PreferenceIcons()
    : cpu(iconLabel(u"cpuIcon"_s, 26, 22)), power(iconLabel(u"powerIcon"_s, 26, 22)),
      speed(iconLabel(u"speedIcon"_s, 26, 22)), info(iconLabel(u"infoIcon"_s, 16, 16)),
      counterWarning(iconLabel(u"counterWarningIcon"_s, 16, 16)),
      powerWarning(iconLabel(u"powerWarningIcon"_s, 16, 16)), saveWarning(iconLabel(u"saveWarningIcon"_s, 16, 16)),
      graphs{iconLabel(u"recordCpuIcon"_s, 22, 22), iconLabel(u"recordMemoryIcon"_s, 22, 22),
             iconLabel(u"recordDiskIcon"_s, 22, 22), iconLabel(u"recordNetworkIcon"_s, 22, 22),
             iconLabel(u"recordGpuIcon"_s, 22, 22), iconLabel(u"recordHiddenIcon"_s, 22, 22)}
{
}

static QPixmap iconPixmap(const QWidget &dialog, const QString &name, int size)
{
    return KDE::icon(name, KIconColors(dialog.palette())).pixmap(QSize(size, size), dialog.devicePixelRatioF());
}

void PreferenceIcons::showCpu(const QWidget &dialog, bool shown)
{
    m_cpuShown = shown;
    if (!shown || std::exchange(m_cpuLoaded, true))
        return;
    cpu->setPixmap(iconPixmap(dialog, u"cpu"_s, 22));
    power->setPixmap(iconPixmap(dialog, u"preferences-system-power-management"_s, 22));
    speed->setPixmap(iconPixmap(dialog, u"speedometer"_s, 22));
    info->setPixmap(iconPixmap(dialog, u"dialog-information"_s, 16));
    for (auto *label : {counterWarning, powerWarning})
        label->setPixmap(saveWarning->pixmap());
}

void PreferenceIcons::refresh(const QWidget &dialog)
{
    const auto dpr = dialog.devicePixelRatioF();
    const KIconColors colors(dialog.palette());
    saveWarning->setPixmap(iconPixmap(dialog, u"dialog-warning"_s, 16));
    m_cpuLoaded = false;
    showCpu(dialog, m_cpuShown);

    // The sidebar's icons and fallbacks (NavigationRail::reloadIcons()), so
    // other icon themes and desktops without KDE's don't leave a blank.
    const auto themed = [&](std::initializer_list<QString> names, QStyle::StandardPixmap fallback) {
        for (const auto &name : names) {
            // One lookup, like iconPixmap() but null for a missing icon.
            const auto icon = KIconLoader::global()->loadScaledIcon(name, KIconLoader::Desktop, dpr, QSize(22, 22),
                KIconLoader::DefaultState, {}, nullptr, true, colors);
            if (!icon.isNull())
                return icon;
        }
        for (const auto &name : names) {
            if (const auto icon = QIcon::fromTheme(name); !icon.isNull())
                return icon.pixmap(QSize(22, 22), dpr);
        }
        return dialog.style()->standardIcon(fallback, nullptr, &dialog).pixmap(QSize(22, 22), dpr);
    };
    graphs[0]->setPixmap(themed({u"show-gpu-effects"_s, u"cpu-symbolic"_s, u"cpu"_s, u"computer"_s},
                                QStyle::SP_ComputerIcon));
    graphs[1]->setPixmap(themed({u"dialog-memory"_s, u"memory"_s, u"computer"_s}, QStyle::SP_ComputerIcon));
    graphs[2]->setPixmap(themed({u"drive-harddisk"_s}, QStyle::SP_DriveHDIcon));
    graphs[3]->setPixmap(themed({u"network-wired"_s, u"network-workgroup"_s}, QStyle::SP_DriveNetIcon));
    graphs[4]->setPixmap(themed({u"monitor"_s, u"video-display"_s}, QStyle::SP_ComputerIcon));
    graphs[5]->setPixmap(themed({u"view-hidden"_s, u"view-conceal-symbolic"_s, u"window-minimize"_s,
                                 u"window-minimize-symbolic"_s}, QStyle::SP_TitleBarMinButton));
}

QLabel *wrappedText(const QString &text)
{
    auto *label = new WrappedLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QLabel *preferenceText(const QString &text)
{
    auto *label = wrappedText(text);
    auto font = label->font();
    if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * 0.9);
    label->setFont(font);
    return label;
}

PreferenceSwitch::PreferenceSwitch(bool system) : system(system)
{
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    QAccessible::registerAccessibleInterface(new AccessibleSwitch(this));
    refresh();
}

void PreferenceSwitch::nextCheckState()
{
    if (!system)
        QAbstractButton::nextCheckState();
}

QSize PreferenceSwitch::sizeHint() const
{
    return {2 * trackHeight + 4, trackHeight + 4};
}

void PreferenceSwitch::refresh()
{
    trackHeight = fontMetrics().height();
    const auto pal = palette();
    const auto window = pal.color(QPalette::Active, QPalette::Window);
    const auto text = pal.color(QPalette::Active, QPalette::WindowText);
    on = pal.color(QPalette::Active, QPalette::Highlight);
    off = mix(window, text, 0.12);
    border = mix(window, text, 0.35);
    knob = pal.color(QPalette::Active, QPalette::Button);
    outline = mix(window, text, 0.30);
    update();
}

void PreferenceSwitch::changeEvent(QEvent *event)
{
    QAbstractButton::changeEvent(event);
    if (paletteChanged(event) || event->type() == QEvent::FontChange)
        refresh();
}

void PreferenceSwitch::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int h = trackHeight;
    const QRectF track(2.5, 2.5, 2 * h - 1, h - 1);
    if (!isEnabled())
        p.setOpacity(0.45);
    if (hasFocus()) {
        p.setPen(QPen(on, 1.5));
        p.drawRoundedRect(track.adjusted(-2, -2, 2, 2), h / 2. + 2, h / 2. + 2);
    }
    p.setPen(isChecked() ? on : border);
    p.setBrush(isChecked() ? on : off);
    p.drawRoundedRect(track, h / 2., h / 2.);
    const double d = h - 4;
    const double x = isChecked() != isRightToLeft() ? track.right() - 2 - d : track.left() + 2;
    p.setPen(outline);
    p.setBrush(knob);
    p.drawEllipse(QRectF(x, track.top() + 2, d, d));
}

PreferenceCard::PreferenceCard() : note(false)
{
    refresh();
}

PreferenceCard::PreferenceCard(QLabel *icon, const QString &warning) : note(true)
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(8, 6, 8, 6);
    row->setSpacing(8);
    row->addWidget(icon, 0, Qt::AlignTop);
    row->addWidget(preferenceText(warning), 1);
    refresh();
}

void PreferenceCard::refresh()
{
    if (note) {
        const KColorScheme scheme(QPalette::Active, KColorScheme::Window);
        background = scheme.background(KColorScheme::NeutralBackground).color();
        border = mix(background, scheme.foreground(KColorScheme::NeutralText).color(), 0.5);
    } else {
        const auto pal = palette();
        background = pal.base().color();
        border = mix(pal.window().color(), pal.windowText().color(), 0.2);
    }
    update();
}

void PreferenceCard::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (paletteChanged(event))
        refresh();
}

void PreferenceCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(border);
    p.setBrush(background);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
}

StatusPill::StatusPill()
{
    setContentsMargins(8, 1, 8, 1);
    setAlignment(Qt::AlignCenter);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    refresh();
}

void StatusPill::refresh()
{
    const KColorScheme scheme(QPalette::Active, KColorScheme::View);
    ink[Plain] = palette().windowText().color();
    ink[Positive] = scheme.foreground(KColorScheme::PositiveText).color();
    ink[Neutral] = scheme.foreground(KColorScheme::NeutralText).color();
    fill[Plain] = mix(palette().window().color(), ink[Plain], 0.1);
    fill[Positive] = scheme.background(KColorScheme::PositiveBackground).color();
    fill[Neutral] = scheme.background(KColorScheme::NeutralBackground).color();
    update();
}

void StatusPill::setStatus(const QString &text, Tone tone)
{
    setText(text);
    if (current != tone) {
        current = tone;
        update();
    }
}

void StatusPill::changeEvent(QEvent *event)
{
    QLabel::changeEvent(event);
    if (paletteChanged(event))
        refresh();
}

void StatusPill::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(fill[current]);
    p.drawRoundedRect(QRectF(rect()), height() / 2., height() / 2.);
    p.setPen(ink[current]);
    p.drawText(contentsRect(), Qt::AlignCenter | Qt::TextSingleLine, text());
}
}
