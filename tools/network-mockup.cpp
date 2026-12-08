// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory-preset.h"
#include "network-preset.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QToolButton>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption wifi(u"wifi"_s, u"Preview the Wi-Fi adapter."_s);
    const QCommandLineOption output(u"output"_s, u"Save the mock window as PNG and exit."_s, u"file"_s);
    options.addOptions({wifi, output});
    options.process(app);

    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    About::AboutWindow window(*paths);
    auto *page = About::Mockup::NetworkPreview::open(window);
    About::Mockup::NetworkPreview::populate(*page, options.isSet(wifi));
    window.resize(window.minimumWidth() + 400, 550);
    window.show();

    QTimer::singleShot(90, &window, [&] {
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *rail = toggle->parentWidget()->parentWidget();
        toggle->click();
        QTimer::singleShot(0, &window, [&window, rail] {
            window.resize(window.minimumWidth() + rail->width() - rail->minimumSizeHint().width() + 18, window.height());
        });
    });
    if (options.isSet(output)) {
        QTimer::singleShot(450, &window, [&] {
            app.exit(window.grab().save(options.value(output), "PNG") ? 0 : 1);
        });
    }
    return app.exec();
}
