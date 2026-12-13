// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory-preset.h"
#include "network-preset.h"
#include "interval-preview.h"

#include <QApplication>
#include <QCommandLineParser>

using namespace Qt::StringLiterals;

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
    About::Mockup::IntervalPreview menu;
    if (options.isSet(settings) || options.isSet(paused)) {
        QTimer::singleShot(240, &window, [&] {
            if (!menu.open(window, options.isSet(paused)))
                app.exit(2);
        });
    }
    if (options.isSet(output)) {
        QTimer::singleShot(550, &window, [&] {
            app.exit(menu.save(window, options.value(output), options.isSet(settings) && !options.isSet(paused)));
        });
    }
    return app.exec();
}
