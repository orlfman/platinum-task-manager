// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory-preset.h"
#include "network-preset.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QToolButton>

using namespace Qt::StringLiterals;

namespace
{
void press(QMenu &menu, Qt::Key key)
{
    QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(&menu, &event);
}

bool savePreview(QWidget &window, const QString &path, QMenu *root, QMenu *submenu)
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
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption wifi(u"wifi"_s, u"Preview the Wi-Fi adapter."_s);
    const QCommandLineOption output(u"output"_s, u"Save the mock window as PNG and exit."_s, u"file"_s);
    const QCommandLineOption folded(u"folded"_s, u"Keep the navigation rail folded."_s);
    const QCommandLineOption settings(u"settings"_s, u"Open Settings and its Update Interval submenu."_s);
    const QCommandLineOption paused(u"paused"_s, u"Pause the Network page through Settings."_s);
    options.addOptions({wifi, output, folded, settings, paused});
    options.process(app);

    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    About::AboutWindow window(*paths);
    auto *page = About::Mockup::NetworkPreview::open(window);
    About::Mockup::NetworkPreview::populate(*page, options.isSet(wifi));
    const bool expanded = !options.isSet(folded);
    window.resize(window.minimumWidth() + (expanded ? 400 : 0), 550);
    window.show();

    if (expanded) {
        QTimer::singleShot(90, &window, [&] {
            auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
            auto *rail = toggle->parentWidget()->parentWidget();
            toggle->click();
            QTimer::singleShot(0, &window, [&window, rail] {
                window.resize(window.minimumWidth() + rail->width() - rail->minimumSizeHint().width() + 18, window.height());
            });
        });
    }
    QMenu *root = nullptr;
    QMenu *submenu = nullptr;
    if (options.isSet(settings) || options.isSet(paused)) {
        QTimer::singleShot(240, &window, [&] {
            window.findChild<QToolButton *>(u"navigationSettings"_s)->click();
            root = window.findChild<QMenu *>(u"settingsMenu"_s);
            if (!root || !root->isVisible()) {
                app.exit(2);
                return;
            }
            auto *entry = root->actions().first();
            submenu = entry->menu();
            if (!entry->isVisible() || !submenu) {
                app.exit(2);
                return;
            }
            root->setActiveAction(entry);
            press(*root, Qt::Key_Right);
            if (options.isSet(paused)) {
                submenu->setActiveAction(submenu->actions().last());
                press(*submenu, Qt::Key_Return);
            }
        });
    }
    if (options.isSet(output)) {
        QTimer::singleShot(550, &window, [&] {
            const bool showMenu = options.isSet(settings) && !options.isSet(paused);
            if (showMenu && (!root || !submenu || !root->isVisible() || !submenu->isVisible())) {
                app.exit(2);
                return;
            }
            app.exit(savePreview(window, options.value(output), showMenu ? root : nullptr, submenu) ? 0 : 1);
        });
    }
    return app.exec();
}
