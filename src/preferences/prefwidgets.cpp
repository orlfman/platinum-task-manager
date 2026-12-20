// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "prefwidgets.h"

#include <KColorScheme>
#include <KIconColors>
#include <KIconLoader>
#include <QAccessibleWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QPainter>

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

static QLabel *iconLabel(const QString &name, int width)
{
    auto *label = new QLabel;
    label->setObjectName(name);
    label->setFixedWidth(width);
    return label;
}

PreferenceIcons::PreferenceIcons()
    : cpu(iconLabel(u"cpuIcon"_s, 26)), power(iconLabel(u"powerIcon"_s, 26)),
      speed(iconLabel(u"speedIcon"_s, 26)), info(iconLabel(u"infoIcon"_s, 16)),
      counterWarning(iconLabel(u"counterWarningIcon"_s, 16)), powerWarning(iconLabel(u"powerWarningIcon"_s, 16)),
      saveWarning(iconLabel(u"saveWarningIcon"_s, 16))
{
}

void PreferenceIcons::refresh(const QWidget &dialog)
{
    const KIconColors colors(dialog.palette());
    const auto dpr = dialog.devicePixelRatioF();
    const auto pixmap = [&](const QString &name, int size) {
        return KDE::icon(name, colors).pixmap(QSize(size, size), dpr);
    };
    cpu->setPixmap(pixmap(u"cpu"_s, 22));
    power->setPixmap(pixmap(u"preferences-system-power-management"_s, 22));
    speed->setPixmap(pixmap(u"speedometer"_s, 22));
    info->setPixmap(pixmap(u"dialog-information"_s, 16));
    const auto warning = pixmap(u"dialog-warning"_s, 16);
    for (auto *label : {counterWarning, powerWarning, saveWarning})
        label->setPixmap(warning);
}

QLabel *preferenceText(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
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
