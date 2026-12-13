// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu-preset.h"
#include "memory-preset.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QToolButton>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOptions({
        {u"preset"_s, u"gaming, encoding, asleep, quiet, failed, no-video, no-fan, intel, two, five, none"_s,
         u"name"_s, u"gaming"_s},
        {u"folded"_s, u"Keep the rail folded."_s},
        {u"output"_s, u"Save the window as PNG and exit."_s, u"path"_s}
    });
    parser.process(app);
    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    About::AboutWindow window(*paths);
    window.resize(window.minimumWidth() + 240, 610);
    window.show();
    QTimer::singleShot(300, &window, [&] {
        auto *page = About::Mockup::GpuPreview::open(window);
        About::Mockup::GpuPreview::populate(*page, parser.value(u"preset"_s));
        if (!parser.isSet(u"folded"_s))
            window.findChild<QToolButton *>(u"navigationToggle"_s)->click();
        if (parser.isSet(u"output"_s))
            QTimer::singleShot(350, &window, [&] {
                app.exit(window.grab().save(parser.value(u"output"_s), "PNG") ? 0 : 1);
            });
    });
    return app.exec();
}
