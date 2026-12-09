// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory-preset.h"
#include "processes-preset.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QToolButton>
#include <QListWidget>
#include <QTimer>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption output(u"output"_s, u"Save the synthetic window as PNG and exit."_s, u"file"_s);
    const QCommandLineOption folded(u"folded"_s, u"Keep the navigation rail folded."_s);
    options.addOptions({output, folded});
    options.process(app);

    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    About::AboutWindow window(*paths);
    auto *page = About::Mockup::ProcessPreview::open(window);
    const auto rows = About::Mockup::ProcessPreview::rows(9);
    const bool expanded = !options.isSet(folded);
    window.resize(window.minimumWidth() + (expanded ? 260 : 0), 460);
    window.show();

    QTimer::singleShot(180, &window, [&] {
        About::Mockup::ProcessPreview::freeze(window);
        page->applySample(rows);
        auto *rail = window.findChild<QListWidget *>();
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        if (!expanded && window.width() != window.minimumWidth())
            window.resize(window.minimumWidth(), window.height());
        if (rail->item(0)->text().isEmpty() == expanded)
            toggle->click();
        if (options.isSet(output))
            QTimer::singleShot(60, &window, [&] { app.exit(window.grab().save(options.value(output), "PNG") ? 0 : 2); });
    });
    return app.exec();
}
