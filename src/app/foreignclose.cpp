// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "foreignclose_p.h"
#include "processes/appcontrol.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
QModelIndex parentWindow(const QModelIndex &index)
{
    const int parent = index.data(WindowTasks::ParentHandle).toInt();
    if (parent) {
        const auto *model = index.model();
        for (int i = 0; i < model->rowCount(); ++i) {
            const auto candidate = model->index(i, 0);
            if (candidate.data(WindowTasks::Handle).toInt() == parent)
                return candidate;
        }
    }
    return {};
}
}

ForeignClose::Match ForeignClose::match(const QModelIndex &index) const
{
    auto current = index;
    QString group;
    for (int left = index.model()->rowCount(); current.isValid(); current = parentWindow(current)) {
        if (!left--)
            return Ambiguous;
        const auto app = current.data(appRole).toString();
        if (app.compare(TaskManagerId, Qt::CaseInsensitive) == 0)
            return current == index || group.isEmpty() ? Own : Conflict;
        if (app.isEmpty())
            continue;
        const auto key = app.toCaseFolded();
        const auto game = steamWindow(key);
        if (!game.isEmpty()) {
            if (game != names.value({}))
                return Other;
            return group.isEmpty() || group == game ? Selected : Conflict;
        }
        const auto found = names.constFind(key);
        if (found == names.cend())
            continue;
        if (found->isEmpty())
            return Ambiguous;
        if (!group.isEmpty() && group != *found)
            return Conflict;
        group = *found;
    }
    if (group.isEmpty())
        return Unknown;
    return group == names.value({}) ? Selected : Other;
}

bool ForeignClose::include(const QModelIndex &index) const
{
    const auto result = match(index);
    return result != Own && result != Other;
}

void ForeignClose::snapshot(QAbstractItemModel *model)
{
    for (int row = 0; row < model->rowCount(); ++row) {
        const auto index = model->index(row, 0);
        const auto result = match(index);
        if (result != Own && result != Other)
            choices.append({index, index.data(appRole).toString(), index.data(WindowTasks::ParentHandle).toInt(), result});
    }
}

void ForeignClose::update(QAbstractItemModel *model)
{
    for (auto &choice : choices) {
        const auto &index = choice.index;
        if (!index.isValid() || choice.changed)
            continue;
        if (index.data(appRole).toString() != choice.name
            || index.data(WindowTasks::ParentHandle).toInt() != choice.parent
            || (choice.parent && !parentWindow(index).isValid()) || match(index) != choice.match) {
            choice.changed = true;
        }
    }
    for (int row = 0; row < model->rowCount(); ++row) {
        const auto index = model->index(row, 0);
        if (!index.data(WindowTasks::Incomplete).toBool() && include(index)
            && std::ranges::none_of(choices, [&](const Choice &choice) { return choice.index == index; }))
            later = true;
    }
}

QDialog *ForeignClose::picker(QWidget *owner, const QString &name, bool windowsOnly)
{
    auto *dialog = new QDialog(owner);
    question = dialog;
    dialog->setWindowTitle(QObject::tr("Close Application"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(dialog);
    const auto label = [dialog, layout](const QString &text) {
        auto *line = new QLabel(text, dialog);
        line->setTextFormat(Qt::PlainText);
        line->setWordWrap(true);
        layout->addWidget(line);
        return line;
    };
    auto *heading = label(QObject::tr("Close which windows of %1?").arg(name));
    auto font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    ticks = new QListWidget(dialog);
    ticks->setObjectName(u"closeChoices"_s);
    ticks->setAccessibleName(heading->text());
    ticks->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ticks->setTextElideMode(Qt::ElideMiddle);
    layout->addWidget(ticks);
    int number = 0;
    for (const auto &choice : std::as_const(choices)) {
        QString text = choice.index.data().toString().simplified();
        if (text.isEmpty())
            text = QObject::tr("Untitled window");
        if (choice.match == Unknown)
            text += QObject::tr(" (unknown app)");
        else if (choice.match == Ambiguous)
            text += QObject::tr(" (several possible apps)");
        else if (choice.match == Conflict)
            text += QObject::tr(" (parent belongs to another app)");
        auto *item = new QListWidgetItem(u"%1. %2"_s.arg(++number).arg(text), ticks);
        item->setToolTip(u"<qt>"_s + text.toHtmlEscaped() + u"</qt>"_s);
        item->setCheckState(choice.match == Selected ? Qt::Checked : Qt::Unchecked);
    }
    const auto height = ticks->sizeHintForRow(0);
    ticks->setMinimumHeight(height + 8);
    ticks->setMaximumHeight(height * std::min(10, ticks->count()) + 8);
    label(QObject::tr("The desktop doesn't say which app a window belongs to. Apps can still ask to save."));
    const bool recognized = std::ranges::any_of(choices, [](const auto &item) { return item.match == Selected; });
    auto *none = label(recognized ? QObject::tr("No windows selected.")
                                  : QObject::tr("Platinum Task Manager doesn't know any of these windows as %1's.").arg(name));
    auto *buttons = new QDialogButtonBox(dialog);
    auto *close = buttons->addButton(QObject::tr("Close Selected"), QDialogButtonBox::AcceptRole);
    close->setObjectName(u"closeSelected"_s);
    auto *other = buttons->addButton(QObject::tr("None of These"), QDialogButtonBox::ActionRole);
    other->setObjectName(u"noneOfThese"_s);
    auto *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    for (auto *button : {close, other, cancel})
        button->setAutoDefault(false);
    const auto update = [list = ticks, close, other, none, cancel, windowsOnly] {
        bool any = false;
        for (int i = 0; i < list->count(); ++i)
            any |= list->item(i)->checkState() == Qt::Checked;
        close->setEnabled(any);
        other->setVisible(!any && !windowsOnly);
        none->setVisible(!any);
        auto *active = any ? close : cancel;
        active->setDefault(true);
        if (!any || !list->isVisible())
            active->setFocus();
    };
    update();
    QObject::connect(ticks, &QListWidget::itemChanged, dialog, update);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
    QObject::connect(other, &QPushButton::clicked, dialog, [dialog] { dialog->done(NoneOfThese); });
    QObject::connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
    dialog->resize(std::max(440, buttons->sizeHint().width() + 32), dialog->sizeHint().height());
    return dialog;
}

void ForeignClose::dismiss()
{
    if (question) {
        auto *dialog = question.data();
        question.clear();
        dialog->disconnect();
        dialog->reject();
    }
}
}
