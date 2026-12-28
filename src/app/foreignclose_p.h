// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "processes/windowtasks.h"

#include <QDialog>
#include <QPointer>

class QListWidget;

namespace About
{
// One snapshot per question. A persistent index tracks the handle through
// removals and reordering. Neither a name nor a numeric row is a target.
struct ForeignClose
{
    static constexpr int NoneOfThese = 2;
    enum Match { Own, Other, Unknown, Ambiguous, Conflict, Selected };
    struct Choice {
        QPersistentModelIndex index;
        QString name;
        int parent;
        Match match;
        bool chosen = false;
        bool changed = false;
    };

    QHash<QString, QString> names;
    QList<Choice> choices;
    QPointer<QDialog> question;
    QListWidget *ticks = nullptr;
    int appRole = 0;
    bool later = false;
    bool delayed = false;

    bool include(const QModelIndex &index) const;
    Match match(const QModelIndex &index) const;
    void snapshot(QAbstractItemModel *model);
    void update(QAbstractItemModel *model);
    QDialog *picker(QWidget *owner, const QString &name, bool windowsOnly);
    void dismiss();
};
}
