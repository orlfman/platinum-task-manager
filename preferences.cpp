// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "preferences.h"
#include "privaction.h"

#include <QAccessibleWidget>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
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
        return action == Priv::Action::Off
            ? QObject::tr("This app's rule was removed. Other rules may still allow access until the next restart.")
            : QObject::tr("CPU power is now on.");
    case Priv::Outcome::Status4:
        return QObject::tr("Nothing changed. Check the state and try again.");
    case Priv::Outcome::Status6:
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
    body->addStrut(460 - margins.left() - margins.right());

    connect(m_turnOn, &QPushButton::clicked, this, [this] { triggerAction(Priv::Action::On); });
    connect(m_turnOff, &QPushButton::clicked, this, [this] { triggerAction(Priv::Action::Off); });
    if (m_action) {
        connect(m_action, &PrivAction::started, this, [this] {
            m_messageText = tr("Changing setting…");
            updateActionUi();
            if (isVisible())
                fitDetails();
        });
    }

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
        if (isVisible())
            fitDetails();
    });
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
    if (action == Priv::Action::On) {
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
    m_message->setText(m_messageText);
    m_message->setVisible(!m_messageText.isEmpty());
    m_actionSpacer->setVisible(m_messageText.isEmpty());
    m_actionRow->setVisible(showOn || showOff || !m_messageText.isEmpty());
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
    const auto view = classifyPowerRow(*m_snapshot);
    m_state->setText(view.state);
    const auto details = formatDetails(*m_snapshot, view);
    for (auto *label : {m_name, m_state, m_warning})
        label->setToolTip(details);
    m_details->setText(details);
    updateActionUi();
}
}
