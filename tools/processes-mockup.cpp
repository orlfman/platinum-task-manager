// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory-preset.h"
#include "processes-preset.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QTableView>
#include <sys/eventfd.h>
#include <unistd.h>
#include <QToolButton>
#include <QListWidget>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace
{
bool syntheticActions(About::ProcessPage *page, const QTemporaryDir &root, About::ProcessIdentity identity, bool critical)
{
    const auto path = u"proc/%1/"_s.arg(identity.pid);
    if (!QDir().mkpath(root.filePath(path)))
        return false;
    const auto write = [&](const QString &file, const QByteArray &text) {
        QFile output(root.filePath(path + file));
        return output.open(QIODevice::WriteOnly) && output.write(text) == text.size();
    };
    const auto pid = QByteArray::number(identity.pid);
    const auto uid = QByteArray::number(getuid());
    const auto stat = pid + " (atlas-indexer) S 2 2 2 0 0 0 0 0 0 0 0 0 0 0 20 0 1 0 "
        + QByteArray::number(identity.startTime) + " 4096 1\n";
    const auto status = "Tgid:\t" + pid + "\nPid:\t" + pid + "\nUid:\t"
        + uid + '\t' + uid + '\t' + uid + '\t' + uid + '\n';
    const auto unit = critical ? "/background.slice/plasma-copper-agent.service" : "/app.slice/app-atlas.scope";
    if (!write(u"stat"_s, stat) || !write(u"status"_s, status) || !write(u"image"_s, "synthetic executable")
        || !QFile::link(root.filePath(path + u"image"_s), root.filePath(path + u"exe"_s))
        || !write(u"cgroup"_s, "0::/user.slice/user-" + uid + ".slice/user@" + uid + ".service" + unit + '\n')
        || !write(u"cmdline"_s, "/opt/atlas/bin/atlas-indexer\0--library\0/sample/atlas\0--mode=incremental"_ba)) {
        return false;
    }
    page->setActions([rootPath = root.filePath(u"proc"_s)] {
        About::EndTaskSource source;
        source.procRoot = rootPath;
        source.uid = getuid();
        source.openPidfd = [](int) { return eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK); };
        source.sendSignal = [](int, int) { return 0; };
        return source;
    }, {});
    return true;
}

bool saveScene(QWidget &window, QWidget *surface, const QString &path)
{
    auto image = window.grab();
    if (surface) {
        const auto position = surface->windowType() == Qt::Popup
            ? window.mapFromGlobal(surface->mapToGlobal(QPoint())) : (window.rect().center() - surface->rect().center());
        QPainter painter(&image);
        painter.drawPixmap(position, surface->grab());
    }
    return image.save(path, "PNG");
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);
    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption output(u"output"_s, u"Save the synthetic window as PNG and exit."_s, u"file"_s);
    const QCommandLineOption folded(u"folded"_s, u"Keep the navigation rail folded."_s);
    const QCommandLineOption scene(u"scene"_s, u"Capture an action surface (menu, end, critical, command)."_s, u"scene"_s);
    options.addOptions({output, folded, scene});
    options.process(app);

    const auto action = options.value(scene);
    const QStringList scenes{u"menu"_s, u"end"_s, u"critical"_s, u"command"_s};
    if (!action.isEmpty() && !scenes.contains(action))
        return 2;
    QTemporaryDir fixture;
    const auto paths = About::Mockup::memoryFixturePaths(fixture);
    if (!paths)
        return 1;
    About::AboutWindow window(*paths);
    auto *page = About::Mockup::ProcessPreview::open(window);
    const auto rows = About::Mockup::ProcessPreview::rows(9);
    const auto target = rows.at(action == u"critical"_s ? 1 : 0).identity;
    if (!action.isEmpty() && !syntheticActions(page, fixture, target, action == u"critical"_s))
        return 1;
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
        auto *table = page->findChild<QTableView *>();
        if (!action.isEmpty()) {
            for (int row = 0; row < table->model()->rowCount(); ++row) {
                if (table->model()->index(row, 1).data().toString().toUInt() == target.pid) {
                    table->selectRow(row);
                    const auto cell = table->model()->index(row, 0);
                    const QPoint position = table->visualRect(cell).center();
                    QContextMenuEvent click(QContextMenuEvent::Mouse, position, table->viewport()->mapToGlobal(position));
                    app.sendEvent(table->viewport(), &click);
                    break;
                }
            }
        }
        if (action.isEmpty() && options.isSet(output)) {
            QTimer::singleShot(60, &window, [&] { app.exit(saveScene(window, nullptr, options.value(output)) ? 0 : 2); });
        } else if (!action.isEmpty()) {
            auto *poll = new QTimer(page);
            auto *remaining = new QTimer(poll);
            remaining->setSingleShot(true);
            QObject::connect(remaining, &QTimer::timeout, &app, [&] { app.exit(3); });
            remaining->start(4000);
            poll->callOnTimeout([&, poll, page] {
                auto *menu = page->findChild<QMenu *>(u"processMenu"_s);
                if (menu && menu->isVisible() && action != u"menu"_s)
                    menu->actions().at(action == u"command"_s ? 2 : 1)->trigger();
                const auto name = action == u"command"_s ? u"processCommandLine"_s : u"processConfirmation"_s;
                QWidget *surface = action == u"menu"_s ? static_cast<QWidget *>(menu) : page->findChild<QDialog *>(name);
                if (!surface || !surface->isVisible())
                    return;
                poll->stop();
                if (options.isSet(output))
                    app.exit(saveScene(window, surface, options.value(output)) ? 0 : 2);
                else
                    poll->deleteLater();
            });
            poll->start(15);
        }
    });
    return app.exec();
}
