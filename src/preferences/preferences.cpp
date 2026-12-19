// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "preferences.h"
#include "cpu/cpupage.h"
#include "privaction.h"

#include <QAccessibleWidget>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
const QString RulePath = u"/etc/udev/rules.d/90-platinum-task-manager-rapl.rules"_s;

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

enum class PowerRow {
    UnknownRule,
    ChangedOutside,
    NameConflict,
    On,
    RuleOff,
    RulePartlyOn,
    RuleOtherLive,
    ReadableNoRule,
    OffOrPartlyOn,
    AbsentOtherLive,
};

struct RowView {
    PowerRow row = PowerRow::UnknownRule;
    QString state;
    bool showTurnOn = false;
    bool showTurnOff = false;
};

QString liveUnavailableOrUnknownText(RaplPolicy policy)
{
    return policy == RaplPolicy::Unavailable
        ? QObject::tr("Not available on this CPU")
        : QObject::tr("Unknown");
}

RowView classifyPowerRow(const PowerSnapshot &snapshot)
{
    const auto &rule = snapshot.rule;
    const auto policy = snapshot.access.policy;
    if (rule.state == Priv::RuleState::Unknown || !rule.namesakesKnown)
        return {PowerRow::UnknownRule, QObject::tr("Unknown"), false, false};
    if (rule.state == Priv::RuleState::Changed)
        return {PowerRow::ChangedOutside, QObject::tr("Changed outside this app"), false, false};
    if (!rule.namesakes.empty())
        return {PowerRow::NameConflict, QObject::tr("Name conflict"), false, false};
    if (rule.state == Priv::RuleState::Intact) {
        if (policy == RaplPolicy::On)
            return {PowerRow::On, QObject::tr("On"), false, true};
        if (policy == RaplPolicy::Off)
            return {PowerRow::RuleOff, QObject::tr("Rule installed · Off now"), true, true};
        if (policy == RaplPolicy::Partial)
            return {PowerRow::RulePartlyOn, QObject::tr("Rule installed · Partly on now"), true, true};
        return {PowerRow::RuleOtherLive,
                QObject::tr("%1, this app's rule installed").arg(liveUnavailableOrUnknownText(policy)),
                false, true};
    }
    if (policy == RaplPolicy::On)
        return {PowerRow::ReadableNoRule, QObject::tr("Readable now, no rule from this app"), false, false};
    if (policy == RaplPolicy::Off)
        return {PowerRow::OffOrPartlyOn, QObject::tr("Off"), true, false};
    if (policy == RaplPolicy::Partial)
        return {PowerRow::OffOrPartlyOn, QObject::tr("Partly on"), true, false};
    return {PowerRow::AbsentOtherLive, liveUnavailableOrUnknownText(policy), false, false};
}

// Reserve the widest single-line state text before the first paint so a fast
// worker result never clips the right-aligned state label (#322).
class PolicyLabel final : public QLabel
{
public:
    QSize minimumSizeHint() const override
    {
        if (!m_widest.isValid()) {
            const auto metrics = fontMetrics();
            const QStringList candidates{
                QObject::tr("Unknown"),
                QObject::tr("Changed outside this app"),
                QObject::tr("Name conflict"),
                QObject::tr("On"),
                QObject::tr("Rule installed · Off now"),
                QObject::tr("Rule installed · Partly on now"),
                QObject::tr("%1, this app's rule installed").arg(QObject::tr("Not available on this CPU")),
                QObject::tr("%1, this app's rule installed").arg(QObject::tr("Unknown")),
                QObject::tr("Readable now, no rule from this app"),
                QObject::tr("Off"),
                QObject::tr("Partly on"),
                QObject::tr("Not available on this CPU"),
            };
            for (const auto &text : candidates)
                m_widest = m_widest.expandedTo(metrics.size(Qt::TextSingleLine, text));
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

PowerSnapshot readPowerSnapshot(const SystemPaths &paths, const PrivEnvironment &env, std::stop_token stop)
{
    PowerSnapshot snapshot;
    snapshot.access = readRaplAccess(paths, stop);
    if (stop.stop_requested())
        return snapshot;
    const QByteArray root = QFile::encodeName(env.root);
    const int rootfd = ::open(root.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (rootfd < 0) {
        snapshot.helper = {false, QObject::tr("Could not check the installed helper.")};
        return snapshot;
    }
    snapshot.counters = inspectCounterPolicy(rootfd, env);
    snapshot.rule = Priv::inspectPowerRule(rootfd, env.uid, env.gid);
    const auto helper = env.helperPath.toUtf8();
    const auto pkexec = env.pkexecPath.toUtf8();
    snapshot.helper = checkInstalledHelper(
        rootfd, std::string_view(helper.constData(), static_cast<size_t>(helper.size())),
        std::string_view(pkexec.constData(), static_cast<size_t>(pkexec.size())), env.uid, env.gid);
    ::close(rootfd);
    return snapshot;
}

std::optional<Priv::Request> buildTurnOnRequest(const PowerSnapshot &snapshot)
{
    if (!snapshot.rule.rulesDirExists || snapshot.access.zones.isEmpty()
        || static_cast<size_t>(snapshot.access.zones.size()) > Priv::maxZones)
        return {};
    Priv::Request request{Priv::Action::On, {}, snapshot.rule.id, {}};
    request.zones.reserve(static_cast<size_t>(snapshot.access.zones.size()));
    for (const auto &zone : snapshot.access.zones) {
        if (!zone.inode || *zone.inode == 0 || !zone.mode || *zone.mode > 0777)
            return {};
        request.zones.push_back({zone.name.toStdString(), *zone.inode, *zone.mode});
    }
    return request;
}

QString zoneLines(const QList<RaplZoneAccess> &zones)
{
    QString text;
    for (const auto &zone : zones) {
        const auto mode = zone.mode ? QString::number(*zone.mode, 8).rightJustified(4, u'0') : QObject::tr("unknown");
        text += u"<tt>%1&nbsp;&nbsp;%2</tt><br>"_s.arg(zone.name.toHtmlEscaped(), mode.toHtmlEscaped());
    }
    return text;
}

QString formatDetails(const PowerSnapshot &snapshot, const RowView &view)
{
    QString text;
    switch (view.row) {
    case PowerRow::UnknownRule:
        text += QObject::tr("<p>Could not inspect the udev rules directories. "
                            "This app will not change any files while their state is unknown.</p>");
        break;
    case PowerRow::ChangedOutside:
        text += QObject::tr("<p><tt>%1</tt> was edited or replaced outside this app. "
                            "This app will not overwrite or remove it.</p>")
                    .arg(RulePath.toHtmlEscaped());
        break;
    case PowerRow::NameConflict: {
        QStringList paths;
        for (const auto &path : snapshot.rule.namesakes)
            paths.append(u"<tt>%1</tt>"_s.arg(QString::fromStdString(path).toHtmlEscaped()));
        const auto installed = snapshot.rule.state == Priv::RuleState::Intact
            ? QObject::tr("This app's rule (<tt>%1</tt>) is installed.").arg(RulePath.toHtmlEscaped())
            : QObject::tr("This app's rule (<tt>%1</tt>) is not installed.").arg(RulePath.toHtmlEscaped());
        text += QObject::tr("<p>Another file uses this app's udev rule name: %1. %2 "
                            "Removing this app's rule could activate the other file, so this app will not touch either.</p>")
                    .arg(paths.join(u", "_s), installed);
        break;
    }
    case PowerRow::On:
    case PowerRow::RuleOtherLive: {
        text += QObject::tr("<p>Rule installed at <tt>%1</tt>. "
                            "Turn Off removes this app's rule so it does not apply on future restarts or new zones; "
                            "live permissions on already-present files are left unchanged, and other rules may still allow access.</p>")
                    .arg(RulePath.toHtmlEscaped());
        if (snapshot.rule.id) {
            const auto content = QString::fromStdString(Priv::ruleText(*snapshot.rule.id)).trimmed();
            text += QObject::tr("<p>Installed rule content:<br><tt>%1</tt></p>")
                        .arg(content.toHtmlEscaped().replace(u'\n', u"<br>"_s));
        }
        break;
    }
    case PowerRow::RuleOff:
    case PowerRow::RulePartlyOn: {
        text += QObject::tr("<p>Rule installed at <tt>%1</tt>. "
                            "Turn On grants the selected zones now; on future restarts and new devices, "
                            "the rule is intended to grant package zones when udev processes add events. "
                            "Turn Off removes this app's rule without changing live permissions on already-present files; "
                            "other rules may still allow access.</p>")
                    .arg(RulePath.toHtmlEscaped());
        if (snapshot.rule.id) {
            const auto content = QString::fromStdString(Priv::ruleText(*snapshot.rule.id)).trimmed();
            text += QObject::tr("<p>Installed rule content:<br><tt>%1</tt></p>")
                        .arg(content.toHtmlEscaped().replace(u'\n', u"<br>"_s));
        }
        break;
    }
    case PowerRow::ReadableNoRule:
        text += QObject::tr("<p>Programs can read CPU power now. This app has no rule for it, "
                            "so this may last only until the next restart, and other rules may allow it again after that.</p>");
        break;
    case PowerRow::OffOrPartlyOn: {
        const auto sample = QString::fromStdString(Priv::ruleText(std::string(32, '0'))).trimmed();
        const auto content = QString(sample).replace(QString(32, u'0'), u"<id>"_s);
        text += QObject::tr("<p>Turn On installs <tt>%1</tt> and makes the selected package zones readable now; "
                            "on future restarts and new devices, the rule is intended to grant package zones when udev processes add events.</p>"
                            "<p>Rule content to install:<br><tt>%2</tt></p>")
                    .arg(RulePath.toHtmlEscaped(), content.toHtmlEscaped().replace(u'\n', u"<br>"_s));
        break;
    }
    case PowerRow::AbsentOtherLive:
        break;
    }

    if ((view.showTurnOn || view.showTurnOff) && !snapshot.helper.ok && !snapshot.helper.reason.isEmpty())
        text += u"<p>%1</p>"_s.arg(snapshot.helper.reason.toHtmlEscaped());
    if (view.showTurnOn && !snapshot.rule.rulesDirExists) {
        text += QObject::tr("<p>Turn On is disabled because <tt>/etc/udev/rules.d</tt> does not exist.</p>");
    }
    if (view.showTurnOn && static_cast<size_t>(snapshot.access.zones.size()) > Priv::maxZones) {
        text += QObject::tr("<p>Turn On is disabled because this system has more than %1 RAPL package zones.</p>")
                    .arg(Priv::maxZones);
    }

    const auto &access = snapshot.access;
    if (access.readable.has_value()) {
        text += QObject::tr("<p>Selected prefix: <tt>%1</tt><br>%2This app can read it: %3</p>")
                    .arg(access.prefix.toHtmlEscaped(), zoneLines(access.zones),
                         *access.readable ? QObject::tr("yes") : QObject::tr("no"));
    } else if (access.policy == RaplPolicy::Unavailable) {
        text += QObject::tr("<p>No RAPL package zones found.</p>");
    } else {
        text += QObject::tr("<p>Could not verify the complete set of RAPL package zones.</p>");
    }
    if (!access.worldReadableAliases.isEmpty()) {
        text += QObject::tr("<p>World-readable MMIO alias:<br>%1The primary zone stays selected.</p>")
                    .arg(zoneLines(access.worldReadableAliases));
    }
    return text + u"<p>CVE-2020-8694, CVE-2020-8695<br>AMD CVE-2020-12912</p>"_s;
}

struct CounterRow {
    QString state;
    std::optional<Priv::Action> action{};
};

CounterRow counterRow(const Priv::CounterInspection &c)
{
    using State = Priv::RuleState;
    if (c.state == State::Unknown || !c.live)
        return {QObject::tr("Unknown")};
    if (c.state == State::Changed)
        return {QObject::tr("Changed outside this app")};
    if (c.state == State::Absent) {
        if (*c.live <= 0)
            return {QObject::tr("Allowed now, not by this app")};
        return {QObject::tr("Off"), Priv::Action::CountersOn};
    }
    if (!c.record)
        return {QObject::tr("Unknown")};
    if (*c.live == 0)
        return {QObject::tr("On until restart"), Priv::Action::CountersOff};
    if (*c.live == c.record->previous)
        return {QObject::tr("Change didn't finish"), Priv::Action::CountersOff};
    return {QObject::tr("Changed outside this app (until restart)")};
}

bool isCounterAction(Priv::Action action)
{
    return action == Priv::Action::CountersOn || action == Priv::Action::CountersOff;
}

QString outcomeMessage(Priv::Action action, Priv::Outcome outcome)
{
    switch (outcome) {
    case Priv::Outcome::Dismissed:
        return {};
    case Priv::Outcome::NotAuthorized:
        return QObject::tr("Couldn't get permission");
    case Priv::Outcome::Preflight:
        return QObject::tr("Couldn't start the change");
    case Priv::Outcome::Status0:
        if (action == Priv::Action::CountersOn)
            return QObject::tr("Hardware counters are allowed until restart.");
        if (action == Priv::Action::CountersOff)
            return QObject::tr("The previous hardware counter setting is back in effect.");
        return action == Priv::Action::Off
            ? QObject::tr("This app's rule was removed. Other rules may still allow access until the next restart.")
            : QObject::tr("CPU power is now on.");
    case Priv::Outcome::Status4:
        return QObject::tr("Nothing changed. Check the state and try again.");
    case Priv::Outcome::Status6:
        if (isCounterAction(action))
            return QObject::tr("The change didn't finish. Check Hardware counters before trying again.");
        return QObject::tr("Partly done, check the state below");
    case Priv::Outcome::Uncertain:
        return QObject::tr("Unknown, check before trying again");
    }
    return QObject::tr("Unknown, check before trying again");
}
}

Preferences::Preferences(QWidget *parent, PrivAction *action)
    : QDialog(parent, Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint),
      m_action(action)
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

    m_actionRow = new QWidget;
    auto *actionLayout = new QHBoxLayout(m_actionRow);
    actionLayout->setContentsMargins(0, 10, 0, 0);
    actionLayout->setSpacing(8);
    m_message = new QLabel;
    m_message->setObjectName(u"powerMessage"_s);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_actionSpacer = new QWidget;
    m_actionSpacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    m_turnOn = new QPushButton(tr("Turn On"));
    m_turnOn->setObjectName(u"powerTurnOn"_s);
    m_turnOn->setAutoDefault(false);
    m_turnOn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_turnOff = new QPushButton(tr("Turn Off"));
    m_turnOff->setObjectName(u"powerTurnOff"_s);
    m_turnOff->setAutoDefault(false);
    m_turnOff->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    actionLayout->addWidget(m_message, 1);
    actionLayout->addWidget(m_actionSpacer, 1);
    actionLayout->addWidget(m_turnOn, 0, Qt::AlignTop);
    actionLayout->addWidget(m_turnOff, 0, Qt::AlignTop);
    m_message->hide();
    m_turnOn->hide();
    m_turnOff->hide();
    m_actionRow->hide();
    body->addWidget(m_actionRow);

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
    m_close->setObjectName(u"preferencesClose"_s);
    m_close->setDefault(true);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    body->addWidget(buttons);
    // A layout floor leaves Qt free to raise the minimum for wider text.
    const auto margins = body->contentsMargins();
    body->addStrut(540 - margins.left() - margins.right());
    buildCounterControls();

    connect(m_turnOn, &QPushButton::clicked, this, [this] { triggerAction(Priv::Action::On); });
    connect(m_turnOff, &QPushButton::clicked, this, [this] { triggerAction(Priv::Action::Off); });
    if (m_action) {
        connect(m_action, &PrivAction::started, this, [this](Priv::Action action) {
            m_counterMessage = isCounterAction(action);
            m_messageText = tr("Changing setting…");
            updateActionUi();
            if (isVisible())
                fitDetails();
        });
    }

    connect(m_toggle, &QToolButton::toggled, this, [this](bool expanded) {
        if (expanded)
            m_counterToggle->setChecked(false);
        m_toggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        m_scroll->setVisible(expanded);
        if (isVisible())
            fitDetails();
        QAccessible::State changed;
        changed.expanded = changed.collapsed = true;
        QAccessibleStateChangeEvent event(m_toggle, changed);
        QAccessible::updateAccessibility(&event);
    });
    connect(&m_read, &QFutureWatcherBase::finished, this, [this] {
        displayResult();
        // Keep resize out of paintEvent even when it consumed the result.
        if (isVisible())
            fitDetails();
    });
}

void Preferences::buildCounterControls()
{
    auto *body = static_cast<QVBoxLayout *>(layout());
    int index = 0;
    auto *cpu = new QLabel(tr("CPU"));
    auto bold = cpu->font();
    bold.setBold(true);
    cpu->setFont(bold);
    body->insertWidget(index++, cpu);
    body->insertSpacing(index++, 6);
    m_precise = new QCheckBox(tr("Precise clocks"));
    m_precise->setObjectName(u"preciseClocks"_s);
    body->insertWidget(index++, m_precise);
    body->insertSpacing(index++, 5);
    m_clockNote = new QLabel;
    m_clockNote->setObjectName(u"preciseNote"_s);
    m_clockNote->setWordWrap(true);
    m_clockNote->setTextFormat(Qt::PlainText);
    m_clockNote->setContentsMargins(22, 0, 0, 0);
    body->insertWidget(index++, m_clockNote);
    body->insertSpacing(index++, 18);
    connect(m_precise, &QCheckBox::toggled, this, [this](bool on) {
        if (preciseChanged)
            preciseChanged(on);
    });
    setClockState({}, CounterAccess::Untested, {}, false);

    index += 2; // System access heading and its spacing.
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    m_counterName = new QLabel(tr("Hardware counters"));
    m_counterState = new QLabel;
    m_counterState->setObjectName(u"counterPolicy"_s);
    m_counterState->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_counterState->setWordWrap(true);
    m_counterToggle = new QToolButton;
    m_counterToggle->setObjectName(u"counterToggle"_s);
    QAccessible::registerAccessibleInterface(new AccessibleDetails(m_counterToggle));
    m_counterToggle->setText(tr("Details"));
    m_counterToggle->setAccessibleName(tr("Hardware counter details"));
    m_counterToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_counterToggle->setArrowType(Qt::RightArrow);
    m_counterToggle->setCheckable(true);
    m_counterToggle->setAutoRaise(true);
    m_counterToggle->setFocusPolicy(Qt::StrongFocus);
    row->addWidget(m_counterName);
    row->addWidget(m_counterState, 1);
    row->addWidget(m_counterToggle);
    body->insertLayout(index++, row);
    body->insertSpacing(index++, 5);
    m_counterWarning = new QLabel(tr("Lets any program see what all your CPUs are doing, which can make some "
                                     "attacks easier. It can also let them read CPU power. Until the next restart."));
    m_counterWarning->setWordWrap(true);
    body->insertWidget(index++, m_counterWarning);
    m_counterRow = new QWidget;
    auto *actions = new QHBoxLayout(m_counterRow);
    actions->setContentsMargins(0, 5, 0, 0);
    m_counterResult = new QLabel;
    m_counterResult->setObjectName(u"counterMessage"_s);
    m_counterResult->setTextFormat(Qt::PlainText);
    m_counterResult->setWordWrap(true);
    m_counterAction = new QPushButton;
    m_counterAction->setObjectName(u"counterAction"_s);
    m_counterAction->setAutoDefault(false);
    actions->addWidget(m_counterResult, 1);
    actions->addWidget(m_counterAction, 0, Qt::AlignTop);
    body->insertWidget(index++, m_counterRow);
    m_counterDetails = new QLabel;
    m_counterDetails->setObjectName(u"counterDetails"_s);
    m_counterDetails->setTextFormat(Qt::PlainText);
    m_counterDetails->setWordWrap(true);
    m_counterDetails->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_counterScroll = new QScrollArea;
    m_counterScroll->setFrameShape(QFrame::NoFrame);
    m_counterScroll->setWidgetResizable(true);
    m_counterScroll->setWidget(m_counterDetails);
    m_counterScroll->setBackgroundRole(QPalette::Window);
    m_counterDetails->setAutoFillBackground(false);
    m_counterScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    m_counterScroll->setFocusPolicy(Qt::NoFocus);
    connect(m_counterScroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int low, int high) {
        m_counterScroll->setFocusPolicy(high > low ? Qt::StrongFocus : Qt::NoFocus);
    });
    m_counterScroll->hide();
    body->insertWidget(index++, m_counterScroll, 1);
    body->insertSpacing(index++, 17);
    QWidget::setTabOrder(m_close, m_precise);
    QWidget::setTabOrder(m_precise, m_counterToggle);
    QWidget::setTabOrder(m_counterToggle, m_counterAction);
    QWidget::setTabOrder(m_counterAction, m_counterScroll);
    QWidget::setTabOrder(m_counterScroll, m_toggle);
    connect(m_counterAction, &QPushButton::clicked, this, [this] {
        if (m_snapshot)
            triggerAction(m_snapshot->counters.record ? Priv::Action::CountersOff : Priv::Action::CountersOn);
    });
    connect(m_counterToggle, &QToolButton::toggled, this, [this](bool open) {
        if (open)
            m_toggle->setChecked(false);
        m_counterToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        m_counterScroll->setVisible(open);
        if (isVisible())
            fitDetails();
        QAccessible::State changed;
        changed.expanded = changed.collapsed = true;
        QAccessibleStateChangeEvent event(m_counterToggle, changed);
        QAccessible::updateAccessibility(&event);
    });
}

void Preferences::setClockState(std::optional<bool> enabled, CounterAccess access, ClockStatus status, bool saveFailed)
{
    const QSignalBlocker blocked(m_precise);
    m_precise->setEnabled(enabled.has_value() && bool(preciseChanged));
    m_precise->setChecked(enabled.value_or(false));
    auto note = enabled ? tr("Shows how fast your cores ran between updates. Uses a bit more CPU. "
                             "Uses hardware counters when they're allowed.") : tr("Loading…");
    if (enabled.value_or(false)) {
        if (access == CounterAccess::Untested)
            note += tr(" Open the CPU page to check access.");
        else if (status.reason == CpuClockReason::Permission)
            note += tr(" Waiting for hardware counter access.");
        else if (status.reason != CpuClockReason::None) {
            auto why = clockReasonText(status);
            why[0] = why[0].toUpper();
            note += u' ' + why + u'.';
        }
    }
    if (saveFailed)
        note += tr("\nCouldn't save this setting. It applies only to this session.");
    const bool changed = note != m_clockNote->text();
    if (changed) {
        m_clockNote->setText(note);
        m_precise->setAccessibleDescription(note);
    }
    if (m_counterAccess != access) {
        m_counterAccess = access;
        updateCounterDetails();
    }
    if (isVisible() && changed)
        fitDetails();
}

void Preferences::updateCounterDetails()
{
    if (!m_snapshot)
        return;
    const auto &c = m_snapshot->counters;
    QString access;
    switch (m_counterAccess) {
    case CounterAccess::Untested: access = tr("untested"); break;
    case CounterAccess::Granted: access = tr("allowed"); break;
    case CounterAccess::Denied: access = tr("denied"); break;
    case CounterAccess::Unavailable: access = tr("unavailable"); break;
    }
    auto text = tr("This app's counter access: %1\n/proc/sys/kernel/perf_event_paranoid: %2\nPrevious value: %3")
        .arg(access, c.live ? QString::number(*c.live) : tr("unreadable"),
             c.record ? QString::number(c.record->previous) : tr("unknown"));
    text += tr("\n\nTurn On records the previous value in /run/platinum-task-manager.counters and sets the "
               "live value to 0 until restart. Nothing is written to /etc. Programs with CAP_PERFMON "
               "don't need this change. Other kernel checks or missing hardware can still prevent access.");
    text += tr("\n\nTurn Off restores the previous value for new opens and removes the record. "
               "Programs that already opened counters may keep using them.");
    if (c.record && c.live == c.record->previous)
        text += tr(" The value is already restored. Turn Off will only remove the record.");
    if (!m_snapshot->helper.ok)
        text += u"\n\n"_s + m_snapshot->helper.reason;
    for (auto *label : {m_counterName, m_counterState, m_counterWarning})
        label->setToolTip(text);
    m_counterDetails->setText(text);
}

Preferences::~Preferences()
{
    m_stop.request_stop();
}

void Preferences::setPrivEnvironmentForTest(std::optional<PrivEnvironment> env)
{
    m_testEnv = std::move(env);
}

PrivEnvironment Preferences::activeEnvironment() const
{
    return m_testEnv ? *m_testEnv : defaultPrivEnvironment(m_paths);
}

void Preferences::fitDetails()
{
    const int w = std::max(width(), layout()->totalMinimumSize().width());
    int extra = 0, minimum = 0;
    const bool counters = m_counterToggle->isChecked();
    if (m_toggle->isChecked() || counters) {
        auto *details = counters ? m_counterDetails : m_details;
        auto *scroll = counters ? m_counterScroll : m_scroll;
        const auto margins = layout()->contentsMargins();
        const int needed = details->heightForWidth(w - margins.left() - margins.right());
        const auto *display = screen();
        const int limit = display ? std::max(1, display->availableGeometry().height() / 2) : 400;
        extra = std::min(needed, limit);
        minimum = std::min(extra, scroll->minimumSizeHint().height());
        scroll->setMinimumHeight(minimum);
    }
    layout()->activate();
    // Preserve the height of the wrapped warnings even with large fonts.
    // Only the extra space for the scrollable text is discretionary.
    const int base = layout()->totalHeightForWidth(w);
    const int available = screen() ? screen()->availableGeometry().height() - 50 : base + extra;
    // Lower the floor before collapsing, raise it after expanding so the
    // window only needs to resize once.
    if (minimumHeight() > base + minimum)
        setMinimumHeight(base + minimum);
    resize(w, base + std::clamp(available - base, minimum, extra));
    if (minimumHeight() < base + minimum)
        setMinimumHeight(base + minimum);
}

void Preferences::startRead()
{
    m_stop.request_stop();
    m_stop = {};
    m_pending = true;
    m_read.setFuture(QtConcurrent::run(readPowerSnapshot, m_paths, activeEnvironment(), m_stop.get_token()));
}

void Preferences::resetDisplayForRead()
{
    m_snapshot.reset();
    m_state->setText(tr("Checking…"));
    m_counterState->setText(m_state->text());
    m_counterDetails->setText(m_state->text());
    for (auto *label : {m_counterName, m_counterState, m_counterWarning})
        label->setToolTip({});
    for (auto *label : {m_name, m_state, m_warning})
        label->setToolTip({});
    m_details->setText(m_state->text());
}

void Preferences::showAccess(const SystemPaths &paths)
{
    m_paths = paths;
    startRead();
    resetDisplayForRead();
    if (m_action && m_action->isRunning()) {
        m_counterMessage = isCounterAction(*m_action->activeAction());
        m_messageText = tr("Changing setting…");
        m_unseenOutcome = false;
    } else if (m_unseenOutcome) {
        m_unseenOutcome = false;
    } else {
        m_messageText.clear();
    }
    updateActionUi();
    if (!isVisible()) {
        m_toggle->setChecked(false);
        m_counterToggle->setChecked(false);
        m_close->setFocus();
        resize(layout()->totalMinimumSize());
        fitDetails();
    }
    showNormal();
    raise();
    activateWindow();
}

void Preferences::handleActionFinished(Priv::Action action, Priv::Outcome outcome, const QString &)
{
    resetDisplayForRead();
    m_counterMessage = isCounterAction(action);
    m_messageText = outcomeMessage(action, outcome);
    if (isVisible()) {
        m_unseenOutcome = false;
        startRead();
        updateActionUi();
        fitDetails();
    } else {
        m_unseenOutcome = !m_messageText.isEmpty();
        updateActionUi();
    }
}

void Preferences::triggerAction(Priv::Action action)
{
    if (!m_action || m_action->isRunning() || m_pending || !m_snapshot)
        return;
    std::optional<Priv::Request> request;
    m_counterMessage = isCounterAction(action);
    if (!m_snapshot->helper.ok)
        return;
    if (m_counterMessage) {
        const auto &c = m_snapshot->counters;
        if (counterRow(c).action != action)
            return;
        request = Priv::Request{action, {}, {}, {}, Priv::CounterValues{*c.live, {}}};
        if (c.record) {
            request->ruleId = c.record->id;
            request->counters->previous = c.record->previous;
        }
    } else if (action == Priv::Action::On) {
        request = buildTurnOnRequest(*m_snapshot);
    } else if (m_snapshot->rule.state == Priv::RuleState::Intact && m_snapshot->rule.id) {
        request = Priv::Request{Priv::Action::Off, {}, m_snapshot->rule.id, {}};
    }
    if (!request || !m_action->start(*request, activeEnvironment())) {
        m_messageText = tr("Couldn't start the change");
        updateActionUi();
        if (isVisible())
            fitDetails();
    }
}

void Preferences::updateActionUi()
{
    const bool busy = (m_action && m_action->isRunning()) || m_pending;
    bool showOn = false;
    bool showOff = false;
    bool enableOn = false;
    bool enableOff = false;
    if (m_snapshot) {
        const auto view = classifyPowerRow(*m_snapshot);
        showOn = view.showTurnOn;
        showOff = view.showTurnOff;
        enableOn = showOn && !busy && m_snapshot->helper.ok && buildTurnOnRequest(*m_snapshot).has_value();
        enableOff = showOff && !busy && m_snapshot->helper.ok && m_snapshot->rule.id.has_value();
    }
    m_turnOn->setVisible(showOn);
    m_turnOn->setEnabled(enableOn);
    m_turnOff->setVisible(showOff);
    m_turnOff->setEnabled(enableOff);
    const auto action = m_snapshot ? counterRow(m_snapshot->counters).action : std::nullopt;
    const bool turnOn = action == Priv::Action::CountersOn;
    m_counterAction->setText(turnOn ? tr("Turn On") : tr("Turn Off"));
    m_counterAction->setAccessibleName(turnOn ? tr("Turn on hardware counters") : tr("Turn off hardware counters"));
    m_counterAction->setVisible(action.has_value());
    m_counterAction->setEnabled(action && !busy && m_snapshot->helper.ok && m_action);
    m_counterResult->setText(m_counterMessage ? m_messageText : QString());
    m_counterRow->setVisible(action || !m_counterResult->text().isEmpty());
    m_message->setText(m_counterMessage ? QString() : m_messageText);
    const bool message = !m_message->text().isEmpty();
    m_message->setVisible(message);
    m_actionSpacer->setVisible(!message);
    m_actionRow->setVisible(showOn || showOff || message);
}

bool Preferences::event(QEvent *event)
{
    const bool handled = QDialog::event(event);
    const bool resized = event->type() == QEvent::Resize;
    if (!isVisible() || (!resized && event->type() != QEvent::LayoutRequest))
        return handled;

    // A wrapped label's minimumSizeHint reserves just one line. Update
    // the floor when the width, font or visible contents change.
    if (!resized || static_cast<QResizeEvent *>(event)->oldSize().width() != width()) {
        // The scroll areas use Ignored so Qt omits even their minimum
        // height from totalHeightForWidth. Reserve the open one's share.
        const auto *scroll = m_counterScroll->isVisible() ? m_counterScroll : m_scroll;
        const int minimum = scroll->isVisible() ? scroll->minimumHeight() : 0;
        const int floor = layout()->totalHeightForWidth(width()) + minimum;
        if (minimumHeight() != floor)
            setMinimumHeight(floor);
    }
    // Wayland can still deliver an earlier "Checking…" size after the
    // action rows appear. Native resizes bypass QWidget's minimum. Wait
    // for the configure to finish and recheck against the current layout.
    if (resized && height() < minimumHeight()) {
        QMetaObject::invokeMethod(this, [this] {
            if (isVisible() && height() < minimumHeight())
                resize(width(), minimumHeight());
        }, Qt::QueuedConnection);
    }
    return handled;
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
    m_snapshot = m_read.result();
    m_counterState->setText(counterRow(m_snapshot->counters).state);
    updateCounterDetails();
    const auto view = classifyPowerRow(*m_snapshot);
    m_state->setText(view.state);
    const auto details = formatDetails(*m_snapshot, view);
    for (auto *label : {m_name, m_state, m_warning})
        label->setToolTip(details);
    m_details->setText(details);
    updateActionUi();
}
}
