// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "preferences.h"

#include <QAccessibleWidget>
#include <QDialogButtonBox>
#include <QEvent>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
// A checkable tool button normally reports checked, but not expanded.
class AccessibleDetails final : public QAccessibleWidget
{
public:
    explicit AccessibleDetails(QToolButton *button) : QAccessibleWidget(button, QAccessible::Button) {}

    QAccessible::State state() const override
    {
        auto result = QAccessibleWidget::state();
        result.expandable = true;
        result.expanded = static_cast<QToolButton *>(widget())->isChecked();
        result.collapsed = !result.expanded;
        return result;
    }

    QStringList actionNames() const override { return {pressAction(), setFocusAction()}; }
    void doAction(const QString &action) override
    {
        if (action == pressAction())
            static_cast<QToolButton *>(widget())->click();
        else
            QAccessibleWidget::doAction(action);
    }
};

QString policyText(RaplPolicy policy)
{
    switch (policy) {
    case RaplPolicy::On: return QObject::tr("On (set outside this app)");
    case RaplPolicy::Partial: return QObject::tr("Partly on");
    case RaplPolicy::Off: return QObject::tr("Off");
    case RaplPolicy::Unavailable: return QObject::tr("Not available on this CPU");
    case RaplPolicy::Unknown: return QObject::tr("Unknown");
    }
    return {};
}

// Reserve the full translated state before the first paint. A fast result
// can replace Checking… during that paint, before another layout pass.
class PolicyLabel final : public QLabel
{
public:
    QSize minimumSizeHint() const override
    {
        if (!m_widest.isValid()) {
            const auto metrics = fontMetrics();
            for (auto policy : {RaplPolicy::On, RaplPolicy::Partial, RaplPolicy::Off,
                                RaplPolicy::Unavailable, RaplPolicy::Unknown}) {
                m_widest = m_widest.expandedTo(metrics.size(Qt::TextSingleLine, policyText(policy)));
            }
        }
        return QLabel::minimumSizeHint().expandedTo(m_widest);
    }

protected:
    void changeEvent(QEvent *event) override
    {
        if (event->type() == QEvent::FontChange || event->type() == QEvent::LanguageChange)
            m_widest = {};
        QLabel::changeEvent(event);
    }

private:
    mutable QSize m_widest;
};

QString zoneLines(const QList<RaplZoneAccess> &zones)
{
    QString text;
    for (const auto &zone : zones) {
        const auto mode = zone.mode ? QString::number(*zone.mode, 8).rightJustified(4, u'0') : QObject::tr("unknown");
        text += u"<tt>%1&nbsp;&nbsp;%2</tt><br>"_s.arg(zone.name.toHtmlEscaped(), mode.toHtmlEscaped());
    }
    return text;
}

QString accessDetails(const RaplAccess &access)
{
    QString text;
    if (access.readable.has_value()) {
        text = QObject::tr("<p>Selected prefix: <tt>%1</tt><br>%2This app can read it: %3</p>")
                   .arg(access.prefix.toHtmlEscaped(), zoneLines(access.zones),
                        *access.readable ? QObject::tr("yes") : QObject::tr("no"));
    } else if (access.policy == RaplPolicy::Unavailable) {
        text = QObject::tr("<p>No RAPL package zones found.</p>");
    } else {
        text = QObject::tr("<p>Could not verify the complete set of RAPL package zones.</p>");
    }
    if (!access.worldReadableAliases.isEmpty()) {
        text += QObject::tr("<p>World-readable MMIO alias:<br>%1The primary zone stays selected.</p>")
                    .arg(zoneLines(access.worldReadableAliases));
    }
    return text + u"<p>CVE-2020-8694, CVE-2020-8695<br>AMD CVE-2020-12912</p>"_s;
}
}

Preferences::Preferences(QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint)
{
    setWindowTitle(tr("Preferences"));
    auto *body = new QVBoxLayout(this);
    body->setContentsMargins(20, 18, 20, 16);
    body->setSpacing(0);
    auto *heading = new QLabel(tr("System access"));
    auto bold = heading->font();
    bold.setBold(true);
    heading->setFont(bold);
    body->addWidget(heading);
    body->addSpacing(14);

    m_name = new QLabel(tr("CPU power"));
    m_state = new PolicyLabel;
    m_state->setObjectName(u"powerPolicy"_s);
    m_state->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_toggle = new QToolButton;
    QAccessible::registerAccessibleInterface(new AccessibleDetails(m_toggle));
    m_toggle->setText(tr("Details"));
    m_toggle->setAccessibleName(m_toggle->text());
    m_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toggle->setArrowType(Qt::RightArrow);
    m_toggle->setAutoRaise(true);
    m_toggle->setCheckable(true);
    m_toggle->setFocusPolicy(Qt::StrongFocus);
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    row->addWidget(m_name);
    row->addWidget(m_state, 1);
    row->addWidget(m_toggle);
    body->addLayout(row);
    body->addSpacing(5);

    m_warning = new QLabel(tr("Lets any program see how much power your CPU uses. "
                              "In rare cases that can help someone guess private data."));
    m_warning->setWordWrap(true);
    m_warning->setTextFormat(Qt::PlainText);
    body->addWidget(m_warning);
    m_details = new QLabel;
    m_details->setObjectName(u"powerDetails"_s);
    m_details->setTextFormat(Qt::RichText);
    m_details->setWordWrap(true);
    m_details->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_details->setContentsMargins(0, 12, 0, 0);
    m_scroll = new QScrollArea;
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    // fitDetails adds the initial viewport height separately. Ignore the
    // scroll area's generic size hint so the screen cap applies exactly.
    m_scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    m_scroll->setWidget(m_details);
    m_scroll->setBackgroundRole(QPalette::Window);
    m_details->setAutoFillBackground(false);
    m_scroll->hide();
    // Follow actual overflow, including rewrapping as the user resizes.
    connect(m_scroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int low, int high) {
        m_scroll->setFocusPolicy(high > low ? Qt::StrongFocus : Qt::NoFocus);
    });
    m_scroll->setFocusPolicy(Qt::NoFocus);
    body->addWidget(m_scroll, 1);
    body->addStretch();
    body->addSpacing(20);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    m_close = buttons->button(QDialogButtonBox::Close);
    m_close->setDefault(true);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    body->addWidget(buttons);
    // A layout floor leaves Qt free to raise the minimum for wider text.
    const auto margins = body->contentsMargins();
    body->addStrut(460 - margins.left() - margins.right());

    connect(m_toggle, &QToolButton::toggled, this, [this](bool expanded) {
        m_toggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        // Reserve space before showing the text to avoid laying it out
        // twice, first in the collapsed window and then at full height.
        if (!expanded)
            m_scroll->hide();
        fitDetails();
        if (expanded)
            m_scroll->show();
        QAccessible::State changed;
        changed.expanded = changed.collapsed = true;
        QAccessibleStateChangeEvent event(m_toggle, changed);
        QAccessible::updateAccessibility(&event);
    });
    connect(&m_read, &QFutureWatcherBase::finished, this, [this] {
        displayResult();
        // Keep resize out of paintEvent even when it consumed the result.
        if (isVisible() && m_toggle->isChecked())
            fitDetails();
    });
}

Preferences::~Preferences()
{
    m_stop.request_stop();
}

void Preferences::fitDetails()
{
    const int w = std::max(width(), layout()->totalMinimumSize().width());
    int extra = 0;
    if (m_toggle->isChecked()) {
        const auto margins = layout()->contentsMargins();
        const int needed = m_details->heightForWidth(w - margins.left() - margins.right());
        const auto *display = screen();
        const int limit = display ? std::max(1, display->availableGeometry().height() / 2) : 400;
        extra = std::min(needed, limit);
        m_scroll->setMinimumHeight(std::min(extra, m_scroll->minimumSizeHint().height()));
    }
    layout()->activate();
    resize(w, layout()->totalHeightForWidth(w) + extra);
}

void Preferences::showAccess(const SystemPaths &paths)
{
    m_stop.request_stop();
    m_stop = {};
    m_pending = true;
    m_read.setFuture(QtConcurrent::run(readRaplAccess, paths, m_stop.get_token()));
    m_state->setText(tr("Checking…"));
    for (auto *label : {m_name, m_state, m_warning})
        label->setToolTip({});
    m_details->setText(m_state->text());
    if (!isVisible()) {
        m_toggle->setChecked(false);
        m_close->setFocus();
        resize(layout()->totalMinimumSize());
        fitDetails();
    }
    showNormal();
    raise();
    activateWindow();
}

void Preferences::hideEvent(QHideEvent *event)
{
    if (!event->spontaneous()) {
        m_stop.request_stop();
        m_pending = false;
    }
    QDialog::hideEvent(event);
}

void Preferences::paintEvent(QPaintEvent *event)
{
    // The result can precede the first paint even if its queued signal hasn't.
    if (m_pending && m_read.isFinished())
        displayResult();
    QDialog::paintEvent(event);
}

void Preferences::displayResult()
{
    if (!m_pending || !m_read.isFinished())
        return;
    m_pending = false;
    const auto access = m_read.result();
    m_state->setText(policyText(access.policy));
    const auto details = accessDetails(access);
    for (auto *label : {m_name, m_state, m_warning})
        label->setToolTip(details);
    m_details->setText(details);
}
}
