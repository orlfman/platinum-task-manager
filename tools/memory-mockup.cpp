// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aboutwindow.h"
#include "memory-preset.h"

#include <QApplication>
#include <QToolButton>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const auto args = app.arguments();
    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    const auto history = About::Mockup::memoryHistory(args.contains(u"--dense"_s) ? 500 : 2000);
    About::AboutWindow window(*paths);
    auto *page = About::Mockup::openMemory(window);
    page->setView(About::Mockup::memorySnapshot(), history, About::Mockup::MemoryEndMs);
    window.resize(window.minimumWidth(), 510);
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
