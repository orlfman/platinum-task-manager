// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "disk-preset.h"
#include "memory-preset.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QToolButton>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption disk(u"disk"_s, u"Disk to show, 1 to 6, or 0 for All disks."_s, u"number"_s, u"2"_s);
    const QCommandLineOption count(u"count"_s, u"How many disks there are."_s, u"number"_s, u"6"_s);
    const QCommandLineOption output(u"output"_s, u"Save the mock window as PNG and exit."_s, u"file"_s);
    const QCommandLineOption expanded(u"expanded"_s, u"Show the names in the navigation."_s);
    const QCommandLineOption small(u"small"_s, u"Use the smallest window."_s);
    const QCommandLineOption size(u"size"_s, u"Window size."_s, u"WxH"_s);
    const QCommandLineOption live(u"live"_s, u"Use this computer's disks, read only. --disk still chooses."_s);
    const QCommandLineOption after(u"after"_s, u"With --live and --output, wait this long."_s, u"ms"_s, u"9000"_s);
    options.addOptions({disk, count, output, expanded, small, size, live, after});
    options.process(app);

    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    const bool real = options.isSet(live);
    About::AboutWindow window(real ? About::systemPaths() : *paths);
    auto &store = About::Mockup::DiskPreview::open(window, real);
    auto *page = window.findChild<About::DiskPage *>();
    bool diskOk, countOk, afterOk;
    const int number = options.value(disk).toInt(&diskOk), howMany = options.value(count).toInt(&countOk), delay = options.value(after).toInt(&afterOk);
    if (!diskOk || !countOk || !afterOk || delay < 0 || number < 0 || howMany < 0 || howMany > 6) {
        qCritical("--disk is 0 or a disk's number, --count is 0 to 6, --after isn't negative.");
        return 2;
    }
    // False when there is no such disk.
    const auto choose = [&] {
        const auto &disks = store.inventory().disks;
        if (number > disks.size())
            return false;
        if (number == 0)
            page->selectAll();
        else
            page->select(disks[number - 1].id);
        return true;
    };
    // Only what was asked for gets saved, and only when it's all there.
    const auto capture = [&] {
        if (!options.isSet(output))
            return;
        QTimer::singleShot(real ? delay : 550, &window, [&] {
            if (!real && !About::Mockup::DiskPreview::intact(store)) {
                qCritical("The made-up readings are gone.");
                app.exit(1);
                return;
            }
            app.exit(window.grab().save(options.value(output), "PNG") ? 0 : 1);
        });
    };
    QTimer arrival;
    QElapsedTimer waited;
    waited.start();
    QObject::connect(&arrival, &QTimer::timeout, &window, [&] {
        // The real list, or the end of the window's own first readings.
        if (real ? !store.listed() : !About::Mockup::DiskPreview::freeze(window)) {
            if (options.isSet(output) && waited.elapsed() > 10000) {
                qCritical(real ? "The list of disks didn't arrive." : "The window didn't start up.");
                app.exit(1);
            }
            return;
        }
        arrival.stop();
        if (!real)
            About::Mockup::DiskPreview::populate(*page, store, howMany);
        if (!choose()) {
            qCritical("There is no disk with that number.");
            app.exit(2);
            return;
        }
        capture();
    });
    arrival.start(50);
    window.resize(window.minimumWidth(), options.isSet(small) ? window.minimumHeight() : 600);
    if (const auto wanted = options.value(size).split(u'x'); wanted.size() == 2)
        window.resize(wanted[0].toInt(), wanted[1].toInt());
    window.show();
    if (options.isSet(expanded)) {
        QTimer::singleShot(90, &window, [&] {
            window.resize(window.minimumWidth() + 260, window.height());
            window.findChild<QToolButton *>(u"navigationToggle"_s)->click();
        });
    }
    return app.exec();
}
