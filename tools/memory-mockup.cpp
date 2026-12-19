// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/aboutwindow.h"
#include "memory-preset.h"

#include <QApplication>
#include <QToolButton>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    const auto args = app.arguments();
    QTemporaryDir fixture;
    const bool live = args.contains(u"--live"_s);
    const auto paths = live ? std::optional(About::systemPaths()) : About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    const auto history = About::Mockup::memoryHistory(args.contains(u"--dense"_s) ? 500 : 2000);
    About::AboutWindow window(*paths);
    auto *page = About::Mockup::openMemory(window);
    if (!page)
        return 1;
    if (!live)
        page->setView(About::Mockup::memorySnapshot(args.contains(u"--minimal"_s)), history, About::Mockup::MemoryEndMs);
    window.resize(window.minimumWidth(), 550);
    window.show();
    if (args.contains(u"--expanded"_s)) {
        auto *toggle = window.findChild<QToolButton *>(u"navigationToggle"_s);
        auto *rail = toggle->parentWidget()->parentWidget();
        const int folded = window.width();
        window.resize(folded + 400, window.height());
        QApplication::processEvents();
        toggle->click();
        QApplication::processEvents();
        window.resize(folded + rail->width() - rail->minimumSizeHint().width(), window.height());
    }
    return app.exec();
}
