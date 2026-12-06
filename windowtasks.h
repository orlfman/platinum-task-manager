// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractItemModel>
#include <QtPlugin>

namespace About
{
struct WindowTasks {
    virtual ~WindowTasks() = default;
    virtual QAbstractItemModel *create(QObject *parent) = 0;
    virtual void closeWindow(QAbstractItemModel *model, const QModelIndex &index) = 0;
    int appId;
    int pid;
    int closable;
};
}
Q_DECLARE_INTERFACE(About::WindowTasks, "io.github.orlfman.PlatinumTaskManager.WindowTasks/1")
