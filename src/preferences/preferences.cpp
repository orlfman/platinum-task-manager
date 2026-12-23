// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "preferences.h"
#include "cpu/cpupage.h"
#include "privaction.h"

#include <KIconLoader>

#include <QAccessibleWidget>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QShortcut>
#include <QTabBar>
#include <QStyle>
#include <QWindow>
#include <QEvent>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScopedValueRollback>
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
class PolicyLabel final : public StatusPill
{
public:
    QSize minimumSizeHint() const override
    {
        auto size = QLabel::minimumSizeHint();
        if (text() == QObject::tr("Checking…"))
            size.setWidth(std::max(size.width(), reservedWidth()));
        return size;
    }

    int reservedWidth() const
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
        const auto margins = contentsMargins();
        return m_widest.width() + margins.left() + margins.right();
    }

protected:
    void changeEvent(QEvent *event) override
    {
        if (event->type() == QEvent::FontChange || event->type() == QEvent::LanguageChange
            || event->type() == QEvent::ApplicationFontChange || event->type() == QEvent::StyleChange)
            m_widest = {};
        StatusPill::changeEvent(event);
    }

private:
    mutable QSize m_widest;
};

PowerSnapshot readPowerSnapshot(const SystemPaths &paths, const PrivEnvironment &env, std::stop_token stop,
                                std::optional<unsigned> base)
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
    snapshot.support = clockSupport(paths, base);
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

    if (view.showTurnOn && snapshot.rule.rulesDirExists && !buildTurnOnRequest(snapshot)
        && size_t(snapshot.access.zones.size()) <= Priv::maxZones)
        text += QObject::tr("<p>Turn On is disabled because the selected zones could not be verified.</p>");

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
    bool visible = false;
    bool warning = true;
};

CounterRow counterRow(const PowerSnapshot &snapshot)
{
    const auto &c = snapshot.counters;
    using State = Priv::RuleState;
    if (c.state == State::Unknown || !c.live)
        return {QObject::tr("Unknown")};
    if (c.state == State::Changed)
        return {QObject::tr("Changed outside this app"), {}, true};
    if (c.state == State::Absent) {
        if (*c.live <= 0)
            return {QObject::tr("Allowed now, not by this app"), {}, true};
        if (snapshot.support == ClockSupport::Unknown)
            return {QObject::tr("Unknown")};
        if (snapshot.support != ClockSupport::Supported)
            return {QObject::tr("Not available on this CPU"), {}, false, false};
        return {QObject::tr("Off"), Priv::Action::CountersOn};
    }
    if (!c.record)
        return {QObject::tr("Unknown")};
    if (*c.live == 0)
        return {QObject::tr("On until restart"), Priv::Action::CountersOff};
    if (*c.live == c.record->previous)
        return {QObject::tr("Change didn't finish"), Priv::Action::CountersOff};
    return {QObject::tr("Changed outside this app (until restart)"), {}, true};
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

// Navigate in the popup so scrolling or typing on the closed control
// cannot silently change the sampling rate.
class IntervalCombo final : public QComboBox
{
    void wheelEvent(QWheelEvent *event) override { event->ignore(); }

    void keyPressEvent(QKeyEvent *event) override
    {
        const int key = event->key();
        const bool navigation = key >= Qt::Key_Home && key <= Qt::Key_PageDown;
        const bool typing = key != Qt::Key_Space && !event->text().isEmpty() && event->text().front().isPrint()
            && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
        if (!view()->isVisible() && (navigation || typing)) {
            showPopup();
            // Alt+Down/Alt+Up close an open Qt combo popup; open only (#402).
            if (view()->isVisible() && !(event->modifiers() & Qt::AltModifier)) {
                QKeyEvent copy(QEvent::KeyPress, key, event->modifiers(), event->text());
                QApplication::sendEvent(view(), &copy);
            }
            return;
        }
        QComboBox::keyPressEvent(event);
    }
};

static QLabel *heading(const QString &text);

Preferences::Preferences(QWidget *parent, PrivAction *action)
    : QDialog(parent, Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint),
      m_action(action)
{
    setWindowTitle(tr("Preferences"));
    auto *body = new QVBoxLayout(this);
    body->setContentsMargins(18, 18, 18, 18);
    body->setSpacing(8);
    m_icons.refresh(*this);
    connect(KIconLoader::global(), &KIconLoader::iconChanged, this, [this] { m_icons.refresh(*this); });
    m_tabs = new QTabBar;
    m_tabs->setExpanding(false);
    m_tabs->addTab(tr("General"));
    m_tabs->addTab(tr("CPU"));
    m_tabs->setAccessibleTabName(0, tr("General"));
    m_tabs->setAccessibleTabName(1, tr("CPU"));
    body->addWidget(m_tabs);

    m_scroll = new QScrollArea;
    m_scroll->setObjectName(u"preferencesScroll"_s);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    m_scroll->setBackgroundRole(QPalette::Window);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    connect(m_scroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int low, int high) {
        m_scroll->setFocusPolicy(high > low ? Qt::StrongFocus : Qt::NoFocus);
    });
    body->addWidget(m_scroll, 1);
    auto *pages = new QWidget;
    auto *stack = new QVBoxLayout(pages);
    stack->setContentsMargins(0, 0, 0, 0);
    m_general = new QWidget;
    m_cpu = new QWidget;
    stack->addWidget(m_general);
    stack->addWidget(m_cpu);
    stack->addStretch();
    m_cpu->hide();
    m_scroll->setWidget(pages);
    pages->setAutoFillBackground(false);

    auto *general = new QVBoxLayout(m_general);
    general->setContentsMargins(0, 0, 0, 0);
    general->setSpacing(8);
    auto *card = new PreferenceCard;
    general->addWidget(card);
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(12, 12, 12, 12);
    content->setSpacing(8);
    auto *row = new QHBoxLayout;
    auto *label = heading(tr("Default update interval"));
    row->addWidget(label, 1);
    m_interval = new IntervalCombo;
    m_interval->setObjectName(u"defaultInterval"_s);
    m_interval->setAccessibleName(label->text());
    label->setBuddy(m_interval);
    for (const auto rate : UpdateRates)
        m_interval->addItem(intervalText(rate), int(rate));
    m_interval->setCurrentIndex(m_interval->findData(int(UpdateInterval::TwoSeconds)));
    m_interval->setEnabled(false);
    row->addWidget(m_interval);
    content->addLayout(row);
    m_intervalHint = preferenceText(tr("CPU, Memory, Disk, Network and GPU follow this setting unless you pause them "
                                      "or choose an interval for that page. Faster updates use more CPU."));
    content->addWidget(m_intervalHint);
    connect(m_interval, &QComboBox::activated, this, [this](int index) {
        if (intervalChanged)
            intervalChanged(UpdateInterval(m_interval->itemData(index).toInt()));
    });
    buildRecordCard(general);
    general->addStretch();

    auto *cpu = new QVBoxLayout(m_cpu);
    cpu->setContentsMargins(0, 0, 0, 0);
    cpu->setSpacing(8);
    buildCard(cpu, true);
    cpu->addSpacing(6);
    buildCard(cpu, false);
    cpu->addStretch();
    resetDisplayForRead();
    m_saveRow = new QWidget;
    auto *error = new QHBoxLayout(m_saveRow);
    error->setContentsMargins(0, 0, 0, 0);
    error->addWidget(m_icons.saveWarning);
    m_saveNote = preferenceText(tr("Couldn't save preferences. Your changes still apply for this session."));
    m_saveNote->setObjectName(u"preferencesSaveError"_s);
    error->addWidget(m_saveNote, 1);
    m_retry = new QPushButton(tr("Retry"));
    m_retry->setObjectName(u"preferencesRetry"_s);
    m_retry->setAutoDefault(false);
    error->addWidget(m_retry);
    connect(m_retry, &QPushButton::clicked, this, [this] {
        if (retrySave)
            retrySave();
    });
    body->addWidget(m_saveRow);
    m_saveRow->hide();
    connect(m_tabs, &QTabBar::currentChanged, this, &Preferences::updateTab);
    for (int step : {-1, 1}) {
        const auto key = step > 0 ? QKeySequence(Qt::CTRL | Qt::Key_Tab)
                                  : QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab);
        new QShortcut(key, this, [this, step] {
            m_tabs->setCurrentIndex((m_tabs->currentIndex() + step + m_tabs->count()) % m_tabs->count());
        });
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    m_close = buttons->button(QDialogButtonBox::Close);
    m_close->setObjectName(u"preferencesClose"_s);
    m_close->setDefault(true);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    body->addWidget(buttons);

    connect(m_counterAction, &QAbstractButton::clicked, this, [this] {
        triggerAction(m_counterAction->isChecked() ? Priv::Action::CountersOff : Priv::Action::CountersOn);
    });
    connect(m_powerAction, &QAbstractButton::clicked, this, [this] {
        triggerAction(m_powerAction->isChecked() ? Priv::Action::Off : Priv::Action::On);
    });
    connect(m_apply, &QPushButton::clicked, this, [this] { triggerAction(Priv::Action::On); });
    connect(m_precise, &QAbstractButton::clicked, this, [this](bool on) {
        if (preciseChanged)
            preciseChanged(on);
    });
    if (m_action) {
        connect(m_action, &PrivAction::started, this, [this](Priv::Action action) {
            if (m_cpu->isVisible())
                fitDetails(FitReason::Sync);
            m_counterMessage = isCounterAction(action);
            m_messageText = tr("Changing setting…");
            updateActionUi();
            if (m_cpu->isVisible())
                fitDetails(FitReason::Grow);
        });
    }
    connect(&m_read, &QFutureWatcherBase::finished, this, [this] {
        displayResult();
        // Visiting the CPU tab starts this check, so its result must not
        // resize the window (#408). Anything that doesn't fit scrolls.
        m_wantedValid = false;
        if (m_cpu->isVisible())
            fitDetails(FitReason::Layout);
    });
    updateActionUi();
    m_ready = true;
}

static QLabel *heading(const QString &text)
{
    auto *label = new QLabel(text);
    auto font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

static constexpr int CardInset = 12;
static constexpr int HeaderSpacing = 8;

// In the order of the rows and of PreferenceIcons::graphs.
static constexpr std::array RecordRows{&RecordGraphs::cpu, &RecordGraphs::memory, &RecordGraphs::disk, &RecordGraphs::network,
                                       &RecordGraphs::gpu, &RecordGraphs::hidden};

void Preferences::buildRecordCard(QVBoxLayout *body)
{
    auto *card = new PreferenceCard;
    body->addWidget(card);
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(CardInset, 12, CardInset, 12);
    content->setSpacing(10);
    auto *top = new QVBoxLayout;
    top->setSpacing(4);
    top->addWidget(heading(tr("Keep graphs going in the background")));
    top->addWidget(preferenceText(tr("These graphs keep recording while you're on another page, so nothing is "
                                     "missing when you come back. Turn one off if you'd rather it pause.")));
    content->addLayout(top);
    const struct {
        QString id, name, text;
    } rows[] = {
        {u"recordCpu"_s, tr("CPU"), tr("How busy your processor is.")},
        {u"recordMemory"_s, tr("Memory"), tr("How much of your memory is in use.")},
        {u"recordDisk"_s, tr("Disk"), tr("How busy your disks are and how fast they read and write.")},
        {u"recordNetwork"_s, tr("Network"), tr("Download and upload speed for each of your connections.")},
        {u"recordGpu"_s, tr("GPU"), tr("How busy your graphics cards are. Cards that go to sleep to save power "
                                      "are left alone.")},
        {u"recordHidden"_s, tr("When minimized or hidden"), tr("Keep recording even when you can't see this window. "
                                                              "Uses a little more power.")},
    };
    static_assert(std::size(rows) == RecordRows.size());
    for (size_t i = 0; i < RecordRows.size(); ++i) {
        auto *line = new QFrame;
        line->setFrameShape(QFrame::HLine);
        line->setFrameShadow(QFrame::Sunken);
        content->addWidget(line);
        auto *row = new QHBoxLayout;
        row->setSpacing(10);
        row->addWidget(m_icons.graphs[i]);
        auto *words = new QVBoxLayout;
        words->setSpacing(1);
        // Wraps, so a large font or a long translation can't widen the window.
        words->addWidget(wrappedText(rows[i].name));
        m_recordHints[i] = preferenceText(rows[i].text);
        words->addWidget(m_recordHints[i]);
        row->addLayout(words, 1);
        auto *toggle = m_record[i] = new PreferenceSwitch(false);
        toggle->setObjectName(rows[i].id);
        toggle->setAccessibleName(rows[i].name);
        toggle->setAccessibleDescription(rows[i].text);
        toggle->setChecked(true);
        toggle->setEnabled(false);
        row->addWidget(toggle);
        content->addLayout(row);
        connect(toggle, &QAbstractButton::clicked, this, [this] {
            RecordGraphs record;
            for (size_t i = 0; i < RecordRows.size(); ++i)
                record.*RecordRows[i] = m_record[i]->isChecked();
            if (recordChanged)
                recordChanged(record);
        });
    }
}

void Preferences::buildCard(QVBoxLayout *body, bool counters)
{
    auto &name = counters ? m_counterName : m_name;
    auto &state = counters ? m_counterState : m_state;
    auto &action = counters ? m_counterAction : m_powerAction;
    auto &message = counters ? m_counterResult : m_message;
    auto &warning = counters ? m_counterWarning : m_warning;
    auto &toggle = counters ? m_counterToggle : m_toggle;
    auto &details = counters ? m_counterDetails : m_details;
    const auto prefix = counters ? u"counter"_s : u"power"_s;

    if (!counters)
        body->addWidget(heading(tr("System access")));
    auto *card = new PreferenceCard;
    body->addWidget(card);
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(CardInset, 10, CardInset, 12);
    content->setSpacing(8);
    auto *row = new QHBoxLayout;
    row->setSpacing(HeaderSpacing);
    content->addLayout(row);
    row->addWidget(counters ? m_icons.cpu : m_icons.power);
    name = heading(counters ? tr("Hardware counters") : tr("CPU power"));
    row->addWidget(name, 1);
    state = counters ? new StatusPill : new PolicyLabel;
    state->setObjectName(prefix + u"Policy");
    row->addWidget(state, 0, Qt::AlignVCenter);
    if (!counters) {
        m_apply = new QPushButton(tr("Apply now"));
        m_apply->setObjectName(u"powerApply"_s);
        m_apply->setAccessibleName(tr("Apply CPU power access now"));
        m_apply->setAutoDefault(false);
        row->addWidget(m_apply);
    }
    action = new PreferenceSwitch(true);
    action->setObjectName(prefix + u"Action");
    action->setAccessibleName(name->text());
    row->addWidget(action);

    auto *inside = new QVBoxLayout;
    inside->setContentsMargins(34, 0, 0, 0);
    inside->setSpacing(6);
    content->addLayout(inside, 1);
    message = preferenceText({});
    message->setObjectName(prefix + u"Message");
    inside->addWidget(message);
    if (counters) {
        auto *summary = preferenceText(tr("Lets Precise clocks measure CPU speed more accurately."));
        summary->setObjectName(u"counterDescription"_s);
        action->setAccessibleDescription(summary->text());
        inside->addWidget(summary);
    }
    warning = new PreferenceCard(counters ? m_icons.counterWarning : m_icons.powerWarning, counters
        ? tr("Any program can see what all your CPUs are doing. This can make some attacks easier. Turns off at restart.")
        : tr("Any program can see how much power your CPU uses. In rare cases that can help someone guess private data."));
    warning->setObjectName(prefix + u"Warning");
    inside->addWidget(warning);

    toggle = new QToolButton;
    toggle->setObjectName(prefix + u"Toggle");
    QAccessible::registerAccessibleInterface(new AccessibleDetails(toggle));
    toggle->setText(tr("Details"));
    toggle->setAccessibleName(counters ? tr("Hardware counter details") : tr("CPU power details"));
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setArrowType(Qt::RightArrow);
    toggle->setCheckable(true);
    toggle->setAutoRaise(true);
    toggle->setFocusPolicy(Qt::StrongFocus);
    inside->addWidget(toggle, 0, Qt::AlignLeft);
    details = new QLabel;
    details->setObjectName(prefix + u"Details");
    details->setTextFormat(counters ? Qt::PlainText : Qt::RichText);
    details->setWordWrap(true);
    details->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    details->hide();
    inside->addWidget(details);
    connect(toggle, &QToolButton::toggled, this, [this, counters, toggle, details](bool open) {
        if (open)
            (counters ? m_toggle : m_counterToggle)->setChecked(false);
        toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        details->setVisible(open);
        m_pageFit[1] = {};
        if (isVisible())
            fitDetails();
        QAccessible::State changed;
        changed.expanded = changed.collapsed = true;
        QAccessibleStateChangeEvent event(toggle, changed);
        QAccessible::updateAccessibility(&event);
    });
    if (!counters)
        return;

    auto *nested = new QVBoxLayout;
    nested->setContentsMargins(34, 0, 0, 0);
    content->addLayout(nested);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    nested->addWidget(line);
    m_subRow = new QWidget;
    auto *sub = new QVBoxLayout(m_subRow);
    sub->setContentsMargins(0, 0, 0, 0);
    sub->setSpacing(4);
    auto *title = new QHBoxLayout;
    title->setSpacing(8);
    title->addWidget(m_icons.speed);
    title->addWidget(heading(tr("Precise clocks")), 1);
    m_precise = new PreferenceSwitch(false);
    m_precise->setAccessibleName(tr("Precise clocks"));
    m_precise->setObjectName(u"preciseClocks"_s);
    title->addWidget(m_precise);
    sub->addLayout(title);
    m_description = preferenceText(tr("Shows each core's average speed while it was working. "
                                      "Helps you spot slowdowns in games. Uses a little more CPU."));
    m_description->setContentsMargins(34, 0, 0, 0);
    sub->addWidget(m_description);
    nested->addWidget(m_subRow);

    const auto addLine = [nested](QLabel *icon, QLabel *label) {
        auto *wrap = new QWidget;
        auto *box = new QHBoxLayout(wrap);
        box->setContentsMargins(34, 0, 0, 0);
        box->addWidget(icon, 0, Qt::AlignTop);
        box->addWidget(label, 1);
        nested->addWidget(wrap);
        return wrap;
    };
    m_clockNote = preferenceText({});
    m_clockNote->setObjectName(u"preciseNote"_s);
    m_hintRow = addLine(m_icons.info, m_clockNote);
}

void Preferences::setClockState(std::optional<bool> enabled, CounterAccess access, ClockStatus status, bool saveFailed,
                                const ClockPolicy &policy, UpdateInterval rate, bool saving,
                                const RecordGraphs &record)
{
    const bool footerChanged = m_saveFailed != saveFailed;
    if ((saving || !saveFailed) && m_retry->hasFocus())
        m_close->setFocus();
    m_retry->setEnabled(!saving);
    m_interval->setEnabled(enabled.has_value());
    if (m_interval->currentData().toInt() != int(rate))
        m_interval->setCurrentIndex(m_interval->findData(int(rate)));
    for (size_t i = 0; i < RecordRows.size(); ++i) {
        m_record[i]->setEnabled(enabled.has_value());
        m_record[i]->setChecked(record.*RecordRows[i]);
    }
    m_enabled = enabled;
    m_status = status;
    m_policy = policy;
    m_saveFailed = saveFailed;
    const bool canGrow = (footerChanged || m_cpu->isVisible()) && isVisible()
        && !testAttribute(Qt::WA_WState_InPaintEvent);
    if (canGrow)
        fitDetails(FitReason::Sync);
    if (m_counterAccess != access) {
        m_counterAccess = access;
        updateCounterDetails();
    }
    if (updatePrecise() && canGrow)
        fitDetails(FitReason::Grow);
}

bool Preferences::updatePrecise()
{
    using Reason = CpuClockReason;
    QString hint;
    bool available = false;
    if (!m_enabled) {
        hint = tr("Loading…");
    } else if (m_pending || !m_snapshot) {
        hint = tr("Checking…");
    } else {
        auto policy = m_policy;
        policy.observe(m_snapshot->support, m_snapshot->counters.live);
        // A current worker failure wins over a less restrictive file
        // check, even if the two readers cannot agree on this system.
        if (policy.unavailable() == Reason::None && m_policy.observed)
            policy = m_policy;
        const auto reason = policy.unavailable();
        if (reason == Reason::Unsupported || policy.support == ClockSupport::NoBase)
            hint = tr("Precise clocks aren't supported on this CPU.");
        else if (reason == Reason::Open)
            hint = tr("Can't tell whether this CPU supports precise clocks.");
        else if (reason == Reason::Reference)
            hint = tr("Couldn't confirm this CPU's reference clock.");
        else if (reason == Reason::Refused)
            hint = tr("This system refused hardware counters.");
        else if (reason == Reason::Permission)
            hint = tr("Turn on hardware counters to use this.");
        else if (reason == Reason::AccessUnknown)
            hint = tr("Can't tell whether hardware counters are allowed.");
        else {
            available = true;
            if (*m_enabled && (m_status.reason == Reason::Files || m_status.reason == Reason::Offline
                              || m_status.reason == Reason::Open || m_status.reason == Reason::Unsupported)) {
                hint = clockReasonText(m_status);
                hint[0] = hint[0].toUpper();
                hint += u'.';
            }
        }
    }
    const bool failed = m_enabled && m_saveFailed;
    m_precise->setChecked(m_enabled.value_or(false));
    m_subRow->setEnabled(available && bool(preciseChanged));
    const bool changed = m_clockNote->text() != hint || m_saveRow->isHidden() == failed;
    if (!changed)
        return false;
    if (m_clockNote->text() != hint)
        m_pageFit[1] = {};
    m_clockNote->setText(hint);
    m_hintRow->setVisible(!hint.isEmpty());
    m_saveRow->setVisible(failed);
    const auto saveError = failed ? u' ' + m_saveNote->text() : QString();
    m_interval->setAccessibleDescription(m_intervalHint->text() + saveError);
    for (size_t i = 0; i < m_record.size(); ++i)
        m_record[i]->setAccessibleDescription(m_recordHints[i]->text() + saveError);
    auto description = m_description->text();
    if (!hint.isEmpty())
        description += u' ' + hint;
    m_precise->setAccessibleDescription(description + saveError);
    return true;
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
    auto diagnostics = tr("This app's counter access: %1\n/proc/sys/kernel/perf_event_paranoid: %2\nPrevious value: %3")
        .arg(access, c.live ? QString::number(*c.live) : tr("unreadable"),
             c.record ? QString::number(c.record->previous) : tr("unknown"));
    QString text;
    const bool offered = counterRow(*m_snapshot).warning;
    if (!offered) {
        // Not offered here, so don't explain a switch that isn't shown.
        text = tr("This app can't measure your CPU speed this way. ") + (m_snapshot->support == ClockSupport::NoBase
            ? tr("Precise clocks need the base clock from CPUID leaf 0x16, which this CPU doesn't report.")
            : tr("Precise clocks need the APERF and MPERF hardware counters, which this app can't use on this system."));
    } else {
        text = tr("You can still see CPU speed with this off. With both switches on, this app uses "
                  "readings from your CPU to show how fast each core ran between updates. "
                  "This doesn't change how fast your computer runs.");
        text += tr("\n\nTurning this on lets other programs monitor CPU activity until you restart. "
                   "They may also be able to see how much power your CPU uses.");
        if (c.record && c.live == c.record->previous)
            text += tr("\n\nThe previous setting is already back in place. Turning this off will only remove the saved record.");
        else
            text += tr("\n\nTurning this off restores the previous setting. Programs already using the counters "
                       "may keep using them.");
        diagnostics += tr("\n\nWhen you turn this on, the app saves the previous value in /run/platinum-task-manager.counters "
                          "and sets the live value to 0. Nothing is written to /etc. Programs with CAP_PERFMON "
                          "don't need this change. Other kernel checks or missing hardware can still prevent access.");
    }
    if (!m_snapshot->helper.ok)
        text += u"\n\n"_s + m_snapshot->helper.reason;
    text += u"\n\n"_s + diagnostics;
    const auto tip = offered ? tr("You can still see CPU speed with this off.")
                             : tr("Open Details to see why Precise clocks is unavailable.");
    for (auto *label : std::array<QWidget *, 3>{m_counterName, m_counterState, m_counterWarning})
        label->setToolTip(tip);
    if (m_counterDetails->text() != text) {
        m_counterDetails->setText(text);
        m_pageFit[1] = {};
    }
}

Preferences::~Preferences()
{
    disconnect(m_focusChange);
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

void Preferences::watchScreen()
{
    disconnect(m_screenChange);
    if (screen())
        m_screenChange = connect(screen(), &QScreen::availableGeometryChanged, this, [this] { fitDetails(); });
}

void Preferences::fitDetails(FitReason reason)
{
    if (m_fitting || !m_ready)
        return;
    if (reason == FitReason::Sync && (m_wantedValid || !isVisible()))
        return;
    bool refitAfterGrow = false;
    {
        QScopedValueRollback guard(m_fitting, true);
        const bool fit = reason == FitReason::Full || reason == FitReason::Grow;
        const bool measureWanted = fit || reason == FitReason::Sync;
        const int oldWidth = width();
        const int oldHeight = height();
        const auto margins = layout()->contentsMargins();
        const int frame = 2 * m_scroll->frameWidth();
        const int bar = m_scroll->verticalScrollBar()->sizeHint().width();
        int minWidth = minimumWidth();
        if ((reason != FitReason::Resize && reason != FitReason::Sync) || !m_reservedWidth) {
            for (auto *label : {m_name, m_counterName})
                label->parentWidget()->layout()->activate();
            // Reserve the widest header at the dialog level. Hidden controls
            // must take no space between a status pill and its switch (#397).
            if (!m_reservedWidth) {
                // Keep header row height steady when action switches appear after "Checking…".
                m_icons.power->setMinimumHeight(m_powerAction->sizeHint().height());
                m_icons.cpu->setMinimumHeight(m_counterAction->sizeHint().height());
                const int power = m_icons.power->sizeHint().width() + m_name->sizeHint().width()
                    + static_cast<PolicyLabel *>(m_state)->reservedWidth() + m_apply->sizeHint().width()
                    + m_powerAction->sizeHint().width() + 4 * HeaderSpacing;
                const int counters = m_icons.cpu->sizeHint().width() + m_counterName->sizeHint().width()
                    + m_counterState->sizeHint().width() + m_counterAction->sizeHint().width() + 3 * HeaderSpacing;
                m_reservedWidth = std::max(504, 2 * CardInset + std::max(power, counters));
            }
            m_reservedWidth = std::max({m_reservedWidth, m_cpu->layout()->minimumSize().width(),
                                        m_general->layout()->minimumSize().width()});
            minWidth = std::max(layout()->totalMinimumSize().width(),
                                m_reservedWidth + frame + bar + margins.left() + margins.right());
            if (minimumWidth() != minWidth)
                setMinimumWidth(minWidth);
        }
        const int w = !isVisible() && !testAttribute(Qt::WA_Resized) ? minWidth : std::max(width(), minWidth);
        const int inner = w - margins.left() - margins.right();
        // Server-side decorations may be absent from frameGeometry on Wayland.
        const int frameHeight = frameGeometry().height() - height();
        const int decorations = frameHeight > 0 ? frameHeight : std::max(50, style()->pixelMetric(QStyle::PM_TitleBarHeight));
        const int budget = screen() ? screen()->availableGeometry().height() - decorations : 800;
        int fixed = margins.top() + margins.bottom() + frame;
        for (int i = 0; i < layout()->count(); ++i) {
            auto *item = layout()->itemAt(i);
            if (item->widget() != m_scroll && !item->isEmpty())
                fixed += layout()->spacing() + (item->hasHeightForWidth() ? item->heightForWidth(inner)
                                                                          : item->sizeHint().height());
        }
        const int tab = m_tabs->currentIndex();
        auto *page = tab ? m_cpu : m_general;
        auto &cache = m_pageFit[tab];
        const int room = std::max(0, budget - fixed);
        const int floor = fixed + std::min(6 * fontMetrics().lineSpacing(), room / 3);
        const int fullWidth = inner - frame;
        const int narrowWidth = std::max(0, fullWidth - bar);
        const auto measurePage = [&](int index, int cw) {
            auto &fit = m_pageFit[index];
            if (fit.lastWidth != cw || fit.lastHeight <= 0) {
                fit.lastWidth = cw;
                fit.lastHeight = (index ? m_cpu : m_general)->layout()->totalHeightForWidth(cw);
            }
            return fit.lastHeight;
        };
        QSize target = size();
        if (measureWanted) {
            // Size the window for the taller page, so switching tabs never
            // changes it. Keep the tallest closed page height at this width
            // (excluding temporary footer/action messages) so "Checking…"
            // reserves the line a result may need or drop (#407).
            const int pageWanted = std::max(measurePage(0, fullWidth), measurePage(1, fullWidth));
            if (m_baseWidth != fullWidth) {
                m_baseWidth = fullWidth;
                m_basePageHeight = 0;
            }
            if (!m_toggle->isChecked() && !m_counterToggle->isChecked() && m_messageText.isEmpty())
                m_basePageHeight = std::max(m_basePageHeight, pageWanted);
            const int total = fixed + std::max(pageWanted, m_basePageHeight);
            if (reason == FitReason::Sync) {
                m_wantedHeight = total;
                m_wantedValid = true;
                return;
            }
            if (reason == FitReason::Full) {
                m_wantedHeight = total;
                target = QSize(w, std::max(floor, fixed + std::min(room, total - fixed)));
            } else {
                // Add to the user's own height, but never past what the
                // content needs, so repeated messages can't creep (#408).
                const int more = std::max(0, total - m_wantedHeight);
                m_wantedHeight = std::max(m_wantedHeight, total);
                target = QSize(w, std::max({height(), floor, std::min({fixed + room, height() + more, total})}));
            }
            m_wantedValid = true;
        }
        const int limit = target.height() - fixed;
        if (cache.fitLimit != limit) {
            cache.fitWidth = 0;
            cache.fitLimit = limit;
        }
        // Size the content once at the actual wrapping width (#396). When an
        // earlier full-width measurement already proved overflow at or above
        // fullWidth, monotonicity guarantees overflow without re-measuring fullWidth.
        int contentWidth = fullWidth;
        int natural = 0;
        const auto measure = [&](int cw) { return measurePage(tab, cw); };
        const auto measureExact = [&] {
            const int fullHeight = measure(fullWidth);
            m_fitHeight = fixed + fullHeight;
            if (fullHeight > limit) {
                cache.overflow = true;
                cache.overflowWidth = fullWidth;
                cache.overflowHeight = fullHeight;
                contentWidth = narrowWidth;
                natural = measure(narrowWidth);
            } else {
                cache.overflow = false;
                cache.overflowWidth = 0;
                cache.overflowHeight = 0;
                cache.fitWidth = 0;
                natural = fullHeight;
            }
        };
        if (bar <= 0) {
            natural = measure(fullWidth);
            cache.overflow = natural > limit;
            m_fitHeight = fixed + natural;
        } else if (cache.overflow && cache.overflowWidth >= fullWidth && cache.overflowHeight > limit) {
            contentWidth = narrowWidth;
            natural = measure(narrowWidth);
            m_fitHeight = fixed + cache.overflowHeight;
        } else if (cache.overflow && reason == FitReason::Resize && fullWidth > cache.overflowWidth
                   && limit < cache.overflowHeight) {
            // Binary lookahead during widening drags proves overflow across the
            // upcoming span in O(log W) probes while staying exact at fullWidth.
            const int probeWidth = cache.fitWidth > fullWidth ? (fullWidth + cache.fitWidth) / 2 : fullWidth + 256;
            if (probeWidth >= fullWidth + 16) {
                const int probeHeight = page->layout()->totalHeightForWidth(probeWidth);
                if (probeHeight > limit) {
                    cache.overflowWidth = probeWidth;
                    cache.overflowHeight = probeHeight;
                    contentWidth = narrowWidth;
                    natural = measure(narrowWidth);
                    m_fitHeight = fixed + probeHeight;
                } else {
                    cache.fitWidth = probeWidth;
                    measureExact();
                }
            } else {
                measureExact();
            }
        } else {
            measureExact();
        }
        if (m_scroll->widget()->size() != QSize(contentWidth, natural))
            m_scroll->widget()->resize(contentWidth, natural);
        if (minimumHeight() != floor)
            setMinimumHeight(floor);
        if (fit) {
            if (size() != target)
                resize(target);
            layout()->activate();
        } else if (height() != oldHeight || width() != oldWidth) {
            // setMinimumHeight/Width() grew the dialog while m_fitting blocked its
            // Resize event; refit content width once for the settled size (#403).
            refitAfterGrow = true;
        }
    }
    if (refitAfterGrow)
        fitDetails(FitReason::Resize);
}

void Preferences::updateTab()
{
    const bool cpu = m_tabs->currentIndex() == 1;
    auto *old = cpu ? m_general : m_cpu;
    if (focusWidget() && old->isAncestorOf(focusWidget()))
        m_tabs->setFocus();
    old->hide();
    m_icons.showCpu(*this, cpu);
    (cpu ? m_cpu : m_general)->show();
    m_scroll->verticalScrollBar()->setValue(0);
    if (cpu) {
        m_unseenOutcome = false;
        m_tabs->setTabText(1, tr("CPU"));
        m_tabs->setTabToolTip(1, {});
        readIfNeeded();
    }
    // Both tabs share one window size.
    if (isVisible())
        fitDetails(FitReason::Layout);
}

void Preferences::startRead()
{
    m_stop.request_stop();
    m_stop = {};
    m_pending = true;
    m_read.setFuture(QtConcurrent::run(readPowerSnapshot, m_paths, activeEnvironment(), m_stop.get_token(), m_localBase));
}

void Preferences::resetDisplayForRead()
{
    m_wantedValid = false;
    m_pageFit[1] = {};
    m_snapshot.reset();
    m_state->setStatus(tr("Checking…"));
    m_counterState->setStatus(m_state->text());
    m_counterDetails->setText(m_state->text());
    for (auto *label : std::array<QWidget *, 3>{m_counterName, m_counterState, m_counterWarning})
        label->setToolTip({});
    for (auto *label : std::array<QWidget *, 3>{m_name, m_state, m_warning})
        label->setToolTip({});
    m_details->setText(m_state->text());
}

void Preferences::readIfNeeded()
{
    if (!m_stale || !m_cpu->isVisible() || m_pending || (m_action && m_action->isRunning()))
        return;
    m_stale = false;
    resetDisplayForRead();
    startRead();
    updateActionUi();
}

void Preferences::refreshPolicy()
{
    m_stale = true;
    readIfNeeded();
    if (m_cpu->isVisible())
        fitDetails(FitReason::Layout);
}

void Preferences::showAccess(const SystemPaths &paths)
{
    m_paths = paths;
    m_stale = true;
    const bool opening = !isVisible();
    const bool running = m_action && m_action->isRunning();
    if (!opening && running)
        fitDetails(FitReason::Sync);
    if (running) {
        m_counterMessage = isCounterAction(*m_action->activeAction());
        m_messageText = tr("Changing setting…");
    } else if (!m_unseenOutcome) {
        m_messageText.clear();
    }
    if (opening) {
        m_toggle->setChecked(false);
        m_counterToggle->setChecked(false);
        if (running || m_unseenOutcome) {
            if (m_tabs->currentIndex() == 1)
                updateTab();
            else
                m_tabs->setCurrentIndex(1);
        }
        m_close->setFocus();
        resetDisplayForRead();
        updateActionUi();
        // The window is sized for both pages even while one is hidden (#406).
        for (auto *page : {m_general, m_cpu}) {
            if (!page->isVisible())
                refreshPageGeometry(page);
        }
        m_baseWidth = 0;
        m_basePageHeight = 0;
        m_wantedValid = false;
        fitDetails();
    } else {
        updateActionUi();
    }
    showNormal();
    readIfNeeded();
    // The real window frame is known only once shown.
    fitDetails(opening ? FitReason::Full : (running ? FitReason::Grow : FitReason::Layout));
    raise();
    activateWindow();
}

void Preferences::handleActionFinished(Priv::Action action, Priv::Outcome outcome, const QString &)
{
    resetDisplayForRead();
    if (m_cpu->isVisible()) {
        updatePrecise();
        fitDetails(FitReason::Sync);
    }
    m_counterMessage = isCounterAction(action);
    m_messageText = outcomeMessage(action, outcome);
    m_unseenOutcome = !m_cpu->isVisible() && !m_messageText.isEmpty();
    m_tabs->setTabText(1, m_unseenOutcome ? tr("CPU •") : tr("CPU"));
    m_tabs->setTabToolTip(1, m_unseenOutcome ? m_messageText : QString());
    updateActionUi();
    refreshPolicy();
    if (m_cpu->isVisible())
        fitDetails(FitReason::Grow);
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
        if (counterRow(*m_snapshot).action != action)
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
        if (isVisible())
            fitDetails(FitReason::Sync);
        m_messageText = tr("Couldn't start the change");
        updateActionUi();
        if (isVisible())
            fitDetails(FitReason::Grow);
    }
}

void Preferences::updateActionUi()
{
    m_pageFit[1] = {};
    const bool busy = (m_action && m_action->isRunning()) || m_pending;
    const bool allowed = !busy && m_snapshot && m_snapshot->helper.ok && m_action;
    const auto power = m_snapshot ? classifyPowerRow(*m_snapshot) : RowView{};
    const bool apply = power.showTurnOn && power.showTurnOff;
    const bool canOn = allowed && power.showTurnOn && buildTurnOnRequest(*m_snapshot).has_value();
    m_apply->setVisible(apply);
    m_apply->setEnabled(apply && canOn);
    m_powerAction->setVisible(power.showTurnOn || power.showTurnOff || power.row == PowerRow::ReadableNoRule);
    m_powerAction->setEnabled(power.showTurnOff ? allowed && m_snapshot->rule.id.has_value() : canOn);
    m_warning->setVisible(!m_snapshot || power.row != PowerRow::AbsentOtherLive
                          || m_snapshot->access.policy != RaplPolicy::Unavailable);

    const auto counter = m_snapshot ? counterRow(*m_snapshot) : CounterRow{};
    m_counterWarning->setVisible(counter.warning);
    m_counterAction->setVisible(counter.visible || counter.action.has_value());
    m_counterAction->setEnabled(allowed && counter.action.has_value());
    if (m_snapshot) {
        m_powerAction->setChecked(power.showTurnOff || power.row == PowerRow::ReadableNoRule);
        const auto &c = m_snapshot->counters;
        m_counterAction->setChecked(counter.action == Priv::Action::CountersOff || (c.live && *c.live <= 0));
    }
    m_counterResult->setText(m_counterMessage ? m_messageText : QString());
    m_counterResult->setVisible(!m_counterResult->text().isEmpty());
    m_message->setText(m_counterMessage ? QString() : m_messageText);
    m_message->setVisible(!m_message->text().isEmpty());
    updatePrecise();
}

void Preferences::refreshPageGeometry(QWidget *page)
{
    for (auto *widget : page->findChildren<QWidget *>())
        widget->ensurePolished();
    for (auto *lay : page->findChildren<QLayout *>())
        lay->invalidate();
    if (auto *lay = page->layout())
        lay->invalidate();
    for (auto *widget : page->findChildren<QWidget *>())
        widget->updateGeometry();
    page->updateGeometry();
}

void Preferences::invalidateFitMetrics()
{
    m_reservedWidth = 0;
    m_pageFit[0] = {};
    m_pageFit[1] = {};
    m_baseWidth = 0;
    m_basePageHeight = 0;
    m_wantedValid = false;
    if (isVisible()) {
        // Qt defers updateGeometry() across hidden subtrees; flush the
        // inactive tab before measuring both pages (#406).
        for (auto *page : {m_general, m_cpu}) {
            if (!page->isVisible())
                refreshPageGeometry(page);
        }
    }
}

void Preferences::queueMetricRefit()
{
    if (!m_fitMetricsDirty || m_metricRefitPending)
        return;
    m_metricRefitPending = true;
    QMetaObject::invokeMethod(this, [this] {
        m_metricRefitPending = false;
        if (!isVisible())
            return;
        m_fitMetricsDirty = false;
        invalidateFitMetrics();
        fitDetails();
    }, Qt::QueuedConnection);
}

bool Preferences::event(QEvent *event)
{
    const bool handled = QDialog::event(event);
    switch (event->type()) {
    case QEvent::ThemeChange:
    case QEvent::PaletteChange:
    case QEvent::ApplicationPaletteChange:
    case QEvent::StyleChange:
    case QEvent::DevicePixelRatioChange:
        m_icons.refresh(*this);
        break;
    default:
        break;
    }
    if (!m_ready)
        return handled;
    if (event->type() == QEvent::Show) {
        queueMetricRefit();
        watchScreen();
        if (!m_focusChange) {
            m_focusChange = connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
                if (now && m_scroll->widget()->isAncestorOf(now))
                    m_scroll->ensureWidgetVisible(now);
            });
        }
        if (windowHandle() && !m_windowChange) {
            m_windowChange = connect(windowHandle(), &QWindow::screenChanged, this, [this] {
                watchScreen();
                fitDetails();
            });
        }
    }
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange
        || event->type() == QEvent::ApplicationFontChange || event->type() == QEvent::LanguageChange
        || event->type() == QEvent::DevicePixelRatioChange) {
        invalidateFitMetrics();
        m_fitMetricsDirty = true;
    }
    if (isVisible()) {
        switch (event->type()) {
        case QEvent::Resize: {
            m_wantedValid = false;
            const auto old = static_cast<QResizeEvent *>(event)->oldSize();
            if (old.width() == width() && (old.height() < m_fitHeight) == (height() < m_fitHeight))
                break;
            fitDetails(FitReason::Resize);
            break;
        }
        case QEvent::LayoutRequest:
            fitDetails(FitReason::Layout);
            break;
        case QEvent::StyleChange:
        case QEvent::FontChange:
        case QEvent::ApplicationFontChange:
        case QEvent::LanguageChange:
        case QEvent::DevicePixelRatioChange:
            fitDetails();
            // Child widgets may still be receiving the font/style change;
            // queue one settled fit that clears both page caches first (#404).
            // Hidden changes use the same refit on the next show (#405).
            queueMetricRefit();
            break;
        default:
            break;
        }
    }
    return handled;
}

void Preferences::hideEvent(QHideEvent *event)
{
    disconnect(m_focusChange);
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
    if (m_stale) {
        readIfNeeded();
        return;
    }
    m_snapshot = m_read.result();
    m_policy.observe(m_snapshot->support, m_snapshot->counters.live);
    if (policyRead)
        policyRead(m_snapshot->support, m_snapshot->counters.live);
    const auto counter = counterRow(*m_snapshot);
    const auto &c = m_snapshot->counters;
    const bool changed = c.live && (c.state == Priv::RuleState::Changed || c.record.has_value());
    m_counterState->setStatus(counter.state, counter.action == Priv::Action::CountersOff && c.live == 0
        ? StatusPill::Positive : changed ? StatusPill::Neutral : StatusPill::Plain);
    updateCounterDetails();
    const auto view = classifyPowerRow(*m_snapshot);
    const bool neutral = view.row == PowerRow::ChangedOutside || view.row == PowerRow::RulePartlyOn
        || (view.row == PowerRow::OffOrPartlyOn && m_snapshot->access.policy == RaplPolicy::Partial);
    m_state->setStatus(view.state, view.row == PowerRow::On ? StatusPill::Positive
        : neutral ? StatusPill::Neutral : StatusPill::Plain);
    const auto details = formatDetails(*m_snapshot, view);
    const auto tip = tr("Shows how much power your CPU uses, in watts.");
    for (auto *label : std::array<QWidget *, 3>{m_name, m_state, m_warning})
        label->setToolTip(tip);
    m_details->setText(details);
    updateActionUi();
}
}
