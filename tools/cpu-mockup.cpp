// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/aboutwindow.h"
#include "cpu-presets.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPushButton>
#include <QToolButton>
#include <QTimer>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const auto args = app.arguments().mid(1);
    QString preset = args.value(0, "this");
    if (!About::Mockup::presets.contains(preset)) {
        std::fprintf(stderr, "Presets: %s\n", qPrintable(About::Mockup::presets.join(", ")));
        return 2;
    }
    About::AboutWindow window(About::systemPaths());
    window.show();
    auto *page = About::Mockup::open(window);
    const auto view = About::Mockup::preset(preset);
    const QFont small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
    // Large synthetic machines need the same width a window on that machine would request.
    const int extra = About::CpuPage::requiredWidth(window.font(), small, view.cpus.size()) - page->width();
    if (extra > 0)
        window.resize(window.width() + extra, window.height());
    if (preset != "empty")
        page->setView(view);
    if (args.contains("--per-core"))
        page->findChildren<QPushButton *>().at(1)->click();
    if (args.contains("--expanded")) {
        auto *toggle = window.findChild<QToolButton *>(QStringLiteral("navigationToggle"));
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
