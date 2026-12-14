// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QToolButton>

namespace About::Mockup
{
struct IntervalPreview
{
    QMenu *root = nullptr;
    QMenu *submenu = nullptr;

    bool open(QWidget &window, bool paused, bool usage = false)
    {
        window.findChild<QToolButton *>(QStringLiteral("navigationSettings"))->click();
        root = window.findChild<QMenu *>(QStringLiteral("settingsMenu"));
        if (!root || !root->isVisible())
            return false;
        auto *entry = root->actions().at(usage ? 1 : 0);
        submenu = entry->menu();
        if (!entry->isVisible() || !submenu)
            return false;
        root->setActiveAction(entry);
        press(*root, Qt::Key_Right);
        if (paused) {
            submenu->setActiveAction(submenu->actions().last());
            press(*submenu, Qt::Key_Return);
        }
        return true;
    }

    int save(QWidget &window, const QString &path, bool showMenu) const
    {
        if (showMenu && (!root || !submenu || !root->isVisible() || !submenu->isVisible()))
            return 2;
        return savePreview(window, path, showMenu ? root : nullptr, submenu) ? 0 : 1;
    }

private:
    static void press(QMenu &menu, Qt::Key key)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&menu, &event);
    }

    static bool savePreview(QWidget &window, const QString &path, QMenu *root, QMenu *submenu)
    {
        if (!root)
            return window.grab().save(path, "PNG");
        const auto origin = window.mapToGlobal(QPoint());
        const auto position = [origin](const QWidget *widget) { return widget->mapToGlobal(QPoint()) - origin; };
        const auto bounds = window.rect().united(QRect(position(root), root->size()))
                                       .united(QRect(position(submenu), submenu->size()));
        const auto scale = window.devicePixelRatioF();
        QPixmap preview((QSizeF(bounds.size()) * scale).toSize());
        preview.setDevicePixelRatio(scale);
        preview.fill(Qt::transparent);
        QPainter painter(&preview);
        painter.drawPixmap(-bounds.topLeft(), window.grab());
        painter.drawPixmap(position(root) - bounds.topLeft(), root->grab());
        painter.drawPixmap(position(submenu) - bounds.topLeft(), submenu->grab());
        painter.end();
        return preview.save(path, "PNG");
    }
};
}
