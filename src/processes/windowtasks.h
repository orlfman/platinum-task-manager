// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractItemModel>
#include <QtPlugin>

namespace About
{
struct WindowTasks {
    enum Kind { Discovering, KWin, Foreign, Unavailable };
    enum Role { Handle = Qt::UserRole + 500, ParentHandle, Incomplete };
    virtual Kind kind(QAbstractItemModel *) const { return KWin; }
    virtual ~WindowTasks() = default;
    virtual QAbstractItemModel *create(QObject *parent) = 0;
    virtual void release(QAbstractItemModel *model) { model->deleteLater(); }
    virtual void closeWindow(QAbstractItemModel *model, const QModelIndex &index) = 0;
    int appId;
    int pid;
    int closable;
};
}
Q_DECLARE_INTERFACE(About::WindowTasks, "io.github.orlfman.PlatinumTaskManager.WindowTasks/2")
