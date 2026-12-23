// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

// Resize benchmark: GUI-thread CPU per resize step while the window edge is
// dragged, with real system data. Build with -DPTM_BENCHMARKS=ON, run Release.
//
//   QT_QPA_PLATFORM=offscreen build/release/ptm-resize-bench [steps] [runs] [case]
//
// case: expanded-{vertical,horizontal,diagonal}, folded-{vertical,horizontal,diagonal},
// crossing, transitions, cpu, cpu-live, cpu-cores-live, memory, memory-dense, network, disk, disk-all, gpu, processes, or none (default: all), e.g. to run one
// case under `perf record -e cycles:u --user-callchains --call-graph dwarf`.
//
// The window opens collapsed; expanded cases open the rail first.
//
// Each step resizes the window by 1 px (sawtooth over 200 px, like a slow
// drag), then runs the event loop until posted layout and paint work is done.
// CLOCK_THREAD_CPUTIME_ID counts only the GUI thread, so the 2 s sampling
// worker doesn't add noise. Output: median and spread over runs, in µs/step,
// and the GUI CPU % that cost would be at 120 resize steps per second (a drag
// on a 120 Hz display).
#include "app/aboutwindow.h"
#include "cpu-presets.h"
#include "memory-preset.h"
#include "network-preset.h"
#include "disk-preset.h"
#include "gpu-preset.h"
#include "processes-preset.h"
#include "allocation-counter_p.h"
#include <QPushButton>
#include <QAbstractScrollArea>
#include <QFontDatabase>

#include <QApplication>
#include <QHash>
#include <QHelpEvent>
#include <QToolTip>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <QToolButton>
#include <QLineEdit>
#include <QTableView>
#include <QAction>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <vector>

namespace
{
double threadCpuUs()
{
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

// Observe actual delivered paints, so the setView measurement can report
// the renderer separately from formatting, event delivery and composition.
class BenchApplication final : public QApplication
{
public:
    using QApplication::QApplication;
    QWidget *video = nullptr, *vram = nullptr;
    QWidget *timedWidget = nullptr;
    double paintUs = 0;
    int paintCount = 0;
    bool notify(QObject *receiver, QEvent *event) override
    {
        if ((receiver != timedWidget && receiver != video && receiver != vram) || event->type() != QEvent::Paint)
            return QApplication::notify(receiver, event);
        const double start = threadCpuUs();
        const bool result = QApplication::notify(receiver, event);
        paintUs += threadCpuUs() - start;
        ++paintCount;
        return result;
    }
};

void settle(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void flush()
{
    // Layout is deferred with singleShot(0) and painting with UpdateRequest;
    // two passes drain both.
    for (int i = 0; i < 2; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents(QEventLoop::AllEvents);
    }
}

// Counts paint events per widget class, to spot repeated painting.
class PaintCounter : public QObject
{
public:
    QHash<QByteArray, int> counts;
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint) {
            auto *parent = watched->parent();
            QByteArray name = watched->metaObject()->className();
            if (name == "QWidget" && parent) { // item view viewports
                name = QByteArray(parent->metaObject()->className()) + "::viewport";
            }
            ++counts[name];
        }
        return false;
    }
};

struct Result {
    double median, min, max;
};

Result drag(QWidget &window, int dx, int dy, int steps, int runs)
{
    std::vector<double> perStep;
    const QSize base = window.size();
    for (int run = 0; run < runs; ++run) {
        window.resize(base);
        flush();
        const double start = threadCpuUs();
        for (int i = 1; i <= steps; ++i) {
            const int offset = i % 200;
            window.resize(base.width() + dx * offset, base.height() + dy * offset);
            flush();
        }
        perStep.push_back((threadCpuUs() - start) / steps);
    }
    window.resize(base);
    flush();
    std::sort(perStep.begin(), perStep.end());
    return {perStep[perStep.size() / 2], perStep.front(), perStep.back()};
}
}

int main(int argc, char *argv[])
{
    BenchApplication app(argc, argv);
    const int steps = argc > 1 ? std::max(1, atoi(argv[1])) : 2000;
    const int runs = argc > 2 ? std::max(1, atoi(argv[2])) : 7;
    const QByteArray only = argc > 3 ? QByteArray(argv[3]) : QByteArray();

    PaintCounter paints;
    app.installEventFilter(&paints);
    const bool memory = only == "memory" || only == "memory-dense";
    const bool gpu = only == "gpu";
    const bool network = only == "network";
    const bool disk = only == "disk" || only == "disk-all";
    const bool processes = only == "processes";
    std::optional<QTemporaryDir> fixture;
    if (memory || gpu || network || disk || processes)
        fixture.emplace();
    const auto paths = fixture ? About::Mockup::memoryFixturePaths(*fixture) : std::optional(About::systemPaths());
    if (!paths)
        return 1;
    const auto memoryHistory = memory ? About::Mockup::memoryHistory(only == "memory-dense" ? 500 : 2000)
                                      : About::MemoryHistory{};
    About::AboutWindow window(*paths);
    window.show();
    settle(3000); // first sample, icons, fonts
    // The window opens collapsed at its minimum width. Widen it and open the
    // rail docked to learn the fold threshold (page minimum + expanded rail).
    const int opening = window.width();
    const int floor = window.minimumWidth();
    if (opening != floor || window.steadyStateCounters().machineInfoTransfers != 1) {
        std::fprintf(stderr, "Opening geometry has not settled: width %d, minimum %d, machine samples %d\n",
                     opening, floor, window.steadyStateCounters().machineInfoTransfers);
        return 1;
    }
    auto *toggle = window.findChild<QToolButton *>(QStringLiteral("navigationToggle"));
    auto *rail = toggle->parentWidget()->parentWidget();
    window.resize(floor + 400, 400);
    flush();
    toggle->click(); // docked unfold; also releases the start-up fold
    flush();
    const int threshold = floor + rail->width() - rail->minimumSizeHint().width();
    std::printf("opening width %d, min width %d, threshold %d, %d steps x %d runs\n", opening, floor, threshold,
                steps, runs);

    auto measure = [&](const QByteArray &name, int dx, int dy) {
        paints.counts.clear();
        const auto r = drag(window, dx, dy, steps, runs);
        std::printf("%-20s %8.1f us/step (min %.1f, max %.1f)  = %5.2f %% GUI CPU at 120 steps/s\n",
                    name.constData(), r.median, r.min, r.max, r.median * 120 / 1e4);
        std::printf("           paints/step:");
        const double n = double(steps) * runs;
        for (auto it = paints.counts.cbegin(); it != paints.counts.cend(); ++it)
            std::printf(" %s %.2f", it.key().constData(), it.value() / n);
        std::printf("\n");
    };
    for (bool folded : {false, true}) {
        if (folded)
            toggle->click(); // Manual fold persists throughout the width sweep.
        window.resize(folded ? floor : threshold, 400);
        flush();
        for (const QByteArray axis : {"vertical", "horizontal", "diagonal"}) {
            const QByteArray name = (folded ? "folded-" : "expanded-") + axis;
            if (only.isEmpty() || only == name || (!folded && only == axis))
                measure(name, axis != "vertical", axis != "horizontal");
        }
    }
    window.resize(threshold + 17, 400);
    toggle->click(); // Release the manual fold before crossing the boundary.
    window.resize(floor, 400);
    flush();
    if (only.isEmpty() || only == "crossing")
        measure("crossing", 1, 0);
    if (only.isEmpty() || only == "none")
        measure("none", 0, 0);

    if (only.isEmpty() || only == "transitions") {
        auto pair = [&](const char *name, auto first, auto second) {
            std::vector<double> forward, backward;
            for (int i = 0; i < 51; ++i) {
                const double start = threadCpuUs();
                first();
                flush();
                const double middle = threadCpuUs();
                second();
                flush();
                backward.push_back(threadCpuUs() - middle);
                forward.push_back(middle - start);
            }
            std::sort(forward.begin(), forward.end());
            std::sort(backward.begin(), backward.end());
            std::printf("%s %.1f / %.1f us (median per action)\n", name,
                        forward[forward.size() / 2], backward[backward.size() / 2]);
        };
        window.resize(threshold + 17, 400);
        flush();
        const auto click = [&] { toggle->click(); };
        pair("manual fold + unfold", click, click);
        window.resize(floor, 400);
        flush();
        pair("overlay open + close", click, click);
        QAction *cpu = nullptr, *apps = nullptr;
        for (auto *action : window.actions()) {
            if (action->shortcut() == QKeySequence("Ctrl+3"))
                cpu = action;
            if (action->shortcut() == QKeySequence("Ctrl+1"))
                apps = action;
        }
        pair("CPU + Applications", [&] { cpu->trigger(); }, [&] { apps->trigger(); });
    }
    if (memory) {
        auto *page = About::Mockup::openMemory(window);
        const auto snapshot = About::Mockup::memorySnapshot();
        const auto end = About::Mockup::MemoryEndMs;
        page->setView(snapshot, memoryHistory, end);
        for (const bool folded : {false, true}) {
            window.resize(folded ? floor : threshold + 17, 490);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            for (const QByteArray axis : {"vertical", "horizontal", "diagonal"})
                measure(only + (folded ? "-folded-" : "-expanded-") + axis, axis != "vertical", axis != "horizontal");
        }

        app.timedWidget = page->findChild<QWidget *>("memoryGraph");
        app.paintCount = 0;
        std::vector<double> sync, paint, hover, delivery;
        for (int i = 0; i < 101; ++i) {
            app.paintUs = 0;
            const double start = threadCpuUs();
            page->showHistoryThrough(end + i + 1, snapshot.meminfo.summary.total);
            sync.push_back(threadCpuUs() - start);
            flush();
            delivery.push_back(threadCpuUs() - start);
            paint.push_back(app.paintUs);
            const QPoint pos(app.timedWidget->width() - 3 - i % 20, app.timedWidget->height() / 2);
            QHelpEvent help(QEvent::ToolTip, pos, app.timedWidget->mapToGlobal(pos));
            const double input = threadCpuUs();
            QApplication::sendEvent(app.timedWidget, &help);
            hover.push_back(threadCpuUs() - input);
        }
        const auto median = [](auto &values) {
            std::ranges::sort(values);
            return values[values.size() / 2];
        };
        std::printf("%d Memory points, sync %.1f us, through paint %.1f us, paint %.1f us, hover %.1f us (%d paints)\n",
                    memoryHistory.size(), median(sync), median(delivery), median(paint), median(hover), app.paintCount);
        QToolTip::hideText();
        app.timedWidget = nullptr;
    }
    if (processes) {
        using About::Mockup::ProcessPreview;
        const auto start = threadCpuUs();
        auto *page = ProcessPreview::open(window);
        page->applySample(ProcessPreview::rows(140));
        flush();
        const auto cold = threadCpuUs() - start;
        ProcessPreview::freeze(window);
        auto *filter = page->findChild<QLineEdit *>();
        auto *table = page->findChild<QTableView *>();
        for (const bool folded : {false, true}) {
            window.resize(folded ? floor : threshold + 17, 490);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            for (const QByteArray axis : {"vertical", "horizontal", "diagonal"})
                measure(only + (folded ? "-folded-" : "-expanded-") + axis, axis != "vertical", axis != "horizontal");
        }

        app.timedWidget = table->viewport();
        const auto median = [](auto &values) {
            std::ranges::sort(values);
            return values[values.size() / 2];
        };
        for (const int count : {140, 1000}) {
            const auto first = ProcessPreview::rows(count);
            auto second = first;
            for (int row = 0; row < second.size(); row += 4)
                second[row].cpuPercent = 1.9;
            page->applySample(first);
            flush();
            std::vector<double> same, diff, paint, delivery, sort, input, warm;
            std::vector<size_t> sameAllocations, diffAllocations;
            const auto applications = [&] {
                for (auto *action : window.actions())
                    if (action->shortcut() == QKeySequence("Ctrl+1"))
                        action->trigger();
            };
            for (int i = 0; i < 61; ++i) {
                const auto &sample = i % 2 ? first : second;
                allocations = 0;
                countAllocations = true;
                auto now = threadCpuUs();
                page->applySample(sample);
                const auto applied = threadCpuUs() - now;
                countAllocations = false;
                diff.push_back(applied);
                diffAllocations.push_back(allocations);
                app.paintUs = 0;
                flush();
                delivery.push_back(threadCpuUs() - now);
                paint.push_back(app.paintUs);
                allocations = 0;
                countAllocations = true;
                now = threadCpuUs();
                page->applySample(sample);
                const auto repeat = threadCpuUs() - now;
                countAllocations = false;
                same.push_back(repeat);
                sameAllocations.push_back(allocations);
                now = threadCpuUs();
                table->sortByColumn(4, i % 2 ? Qt::AscendingOrder : Qt::DescendingOrder);
                sort.push_back(threadCpuUs() - now);
                now = threadCpuUs();
                filter->setText(i % 2 ? QStringLiteral("atlas") : QStringLiteral("sync"));
                input.push_back(threadCpuUs() - now);
                filter->clear();
                flush();
            }
            for (int i = 0; i < 61; ++i) {
                applications();
                flush();
                const auto now = threadCpuUs();
                ProcessPreview::open(window);
                flush();
                warm.push_back(threadCpuUs() - now);
            }
            std::printf("%d rows: diff %.1f us (%zu alloc), unchanged %.1f us (%zu alloc), paint %.1f us, delivery %.1f us, sort %.1f us, filter %.1f us, warm switch %.1f us; cold open %.1f us\n",
                        count, median(diff), median(diffAllocations), median(same), median(sameAllocations),
                        median(paint), median(delivery), median(sort), median(input), median(warm), cold);
        }
        app.timedWidget = nullptr;
    }
    if (gpu) {
        auto *page = About::Mockup::GpuPreview::open(window);
        About::Mockup::GpuPreview::populate(*page);
        for (const bool folded : {false, true}) {
            window.resize(folded ? floor : threshold + 17, 490);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            for (const QByteArray axis : {"vertical", "horizontal", "diagonal"})
                measure(only + (folded ? "-folded-" : "-expanded-") + axis, axis != "vertical", axis != "horizontal");
        }

        app.timedWidget = page->findChild<QWidget *>("gpuPlot0");
        app.paintCount = 0;
        app.video = page->findChild<QWidget *>("gpuPlot1");
        app.vram = page->findChild<QWidget *>("gpuPlot2");
        std::vector<double> still;
        std::vector<double> sync, paint, hover, delivery;
        for (int i = 0; i < 101; ++i) {
            app.paintUs = 0;
            const auto start = threadCpuUs();
            page->apply(About::Mockup::GpuPreview::sample(241 + i), 500);
            sync.push_back(threadCpuUs() - start);
            flush();
            delivery.push_back(threadCpuUs() - start);
            paint.push_back(app.paintUs);
            const QPoint pos(app.timedWidget->width() - 3 - i % 20, app.timedWidget->height() / 2);
            QHelpEvent help(QEvent::ToolTip, pos, app.timedWidget->mapToGlobal(pos));
            const auto input = threadCpuUs();
            QApplication::sendEvent(app.timedWidget, &help);
            flush();
            hover.push_back(threadCpuUs() - input);
            const auto same = threadCpuUs();
            QApplication::sendEvent(app.timedWidget, &help);
            flush();
            still.push_back(threadCpuUs() - same);
        }
        const auto median = [](auto &values) {
            std::ranges::sort(values);
            return values[values.size() / 2];
        };
        std::printf("%d GPU points, three graphs, sync %.1f us, through paint %.1f us, paint %.1f us, hover %.1f us, repeated %.1f us (%d paints)\n",
                    page->history(0).size(), median(sync), median(delivery),
                    median(paint), median(hover), median(still), app.paintCount);
        QToolTip::hideText();
        app.video = app.vram = app.timedWidget = nullptr;
    }
    if (disk) {
        using Preview = About::Mockup::DiskPreview;
        auto &store = Preview::open(window);
        auto *page = window.findChild<About::DiskPage *>();
        for (int i = 0; i < 200 && !Preview::freeze(window); ++i)
            settle(50);
        Preview::populate(*page, store);
        // Without its graphs, bars and temperature the numbers mean nothing.
        const auto check = [&](const char *when) {
            if (Preview::intact(store))
                return;
            std::fprintf(stderr, "The made-up disks were gone %s. Don't use these numbers.\n", when);
            std::exit(1);
        };
        check("at the start");
        if (only == "disk-all")
            page->selectAll();
        else
            page->select(store.inventory().disks[1].id);
        for (const bool folded : {false, true}) {
            window.resize(folded ? floor : threshold + 17, 560);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            for (const QByteArray axis : {"vertical", "horizontal", "diagonal"})
                measure(only + (folded ? "-folded-" : "-expanded-") + axis, axis != "vertical", axis != "horizontal");
        }
        check("after resizing");
        // One reading of every disk, from counters to finished paint.
        std::vector<About::DiskReading> readings;
        for (const auto &entry : store.inventory().disks)
            readings.push_back({entry.id, store.series(entry.id)->counters});
        std::vector<double> apply, delivery;
        for (int i = 1; i <= 101; ++i) {
            for (auto &reading : readings) {
                reading.counters->sampledAt += std::chrono::milliseconds(500);
                reading.counters->readSectors += 4096 * quint64(1 + i % 7);
                reading.counters->reads += 30;
                reading.counters->readMs += 12;
                reading.counters->busyMs += quint32(20 + 10 * (i % 9));
            }
            const auto now = About::Mockup::DiskEndMs + i * 500;
            if (i % 20 == 1) { // As every ten seconds, and not part of a reading.
                Preview::renewDetails(*page, store, now);
                flush();
            }
            const auto start = threadCpuUs();
            page->applySample(readings, std::chrono::milliseconds(500), false, false, now);
            apply.push_back(threadCpuUs() - start);
            flush();
            delivery.push_back(threadCpuUs() - start);
            check("during the readings");
        }
        std::ranges::sort(apply);
        std::ranges::sort(delivery);
        std::printf("%s: reading of %zu disks, apply %.1f us, through paint %.1f us\n", only.constData(), readings.size(),
                    apply[apply.size() / 2], delivery[delivery.size() / 2]);
    }
    if (network) {
        auto *page = About::Mockup::NetworkPreview::open(window);
        About::Mockup::NetworkPreview::populate(*page, true);
        for (const bool folded : {false, true}) {
            window.resize(folded ? floor : threshold + 17, 490);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            for (const QByteArray axis : {"vertical", "horizontal", "diagonal"})
                measure(only + (folded ? "-folded-" : "-expanded-") + axis, axis != "vertical", axis != "horizontal");
        }

        app.timedWidget = page->findChild<QWidget *>("networkGraph");
        app.paintCount = 0;
        const auto end = About::Mockup::NetworkEndMs;
        std::vector<double> sync, paint, hover, delivery;
        for (int i = 0; i < 101; ++i) {
            app.paintUs = 0;
            const auto start = threadCpuUs();
            page->showHistoryThrough(end + i % 10);
            sync.push_back(threadCpuUs() - start);
            flush();
            delivery.push_back(threadCpuUs() - start);
            paint.push_back(app.paintUs);
            const QPoint pos(app.timedWidget->width() - 3 - i % 20, app.timedWidget->height() / 2);
            QHelpEvent help(QEvent::ToolTip, pos, app.timedWidget->mapToGlobal(pos));
            const auto input = threadCpuUs();
            QApplication::sendEvent(app.timedWidget, &help);
            hover.push_back(threadCpuUs() - input);
        }
        const auto median = [](auto &values) {
            std::ranges::sort(values);
            return values[values.size() / 2];
        };
        std::printf("%d Network points, two series, sync %.1f us, through paint %.1f us, paint %.1f us, hover %.1f us (%d paints)\n",
                    page->series(page->selectedIfindex())->history.size(), median(sync), median(delivery),
                    median(paint), median(hover), app.paintCount);
        QToolTip::hideText();
        app.timedWidget = nullptr;
    }
    if (only == "cpu-live" || only == "cpu-cores-live") {
        auto *page = About::Mockup::open(window);
        if (!page)
            return 1;
        const bool perCore = only == "cpu-cores-live";
        if (perCore)
            page->findChildren<QPushButton *>().at(1)->click();
        settle(8500); // At least three regular samples drawn by the live view.
        for (bool folded : { false, true }) {
            window.resize(folded ? floor : threshold + 17, 400);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            const QByteArray name = only + (folded ? "-folded-" : "-expanded-");
            for (const QByteArray axis : { "vertical", "horizontal", "diagonal" })
                measure(name + axis, axis != "vertical", axis != "horizontal");
        }
    }
    if (only.isEmpty() || only == "cpu" || only == "cpu-dense") {
        window.resize(floor, 400);
        flush();
        const double start = threadCpuUs();
        auto *page = About::Mockup::open(window);
        flush();
        std::printf("Open CPU page %.1f us (includes first build in cpu-only run)\n", threadCpuUs() - start);
        const auto buttons = page->findChildren<QPushButton *>();
        auto view = About::Mockup::preset(only == "cpu-dense" ? "dense" : "this");
        page->setView(view);
        flush();
        const double switchStart = threadCpuUs();
        buttons[1]->click();
        flush();
        std::printf("First Total to Per core %.1f us\n", threadCpuUs() - switchStart);
        for (bool folded : { false, true }) {
            window.resize(folded ? floor : threshold + 17, 400);
            flush();
            if ((rail->width() == rail->minimumSizeHint().width()) != folded)
                toggle->click();
            flush();
            for (int i = 0; i < 2; ++i) {
                buttons[i]->click();
                flush();
                const QByteArray name
                    = QByteArray("cpu-") + (i ? "cores-" : "total-") + (folded ? "folded-" : "expanded-");
                for (const QByteArray axis : { "vertical", "horizontal", "diagonal" })
                    measure(name + axis, axis != "vertical", axis != "horizontal");
            }
        }
        // Time delivery through the next visible paint. The simulation changes
        // a graph point and all columns on every iteration.
        const QStringList presets = only == "cpu-dense" ? QStringList{"dense"}
            : QStringList{"this", "many-128", "many-256"};
        for (const QString &preset : presets) {
            view = About::Mockup::preset(preset);
            const int need = About::CpuPage::requiredWidth(
                page->font(), QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont), view.cpus.size());
            window.resize(std::max(floor, window.width() - page->width() + need), window.height());
            flush();
            for (int i = 0; i < 2; ++i) {
                buttons[i]->click();
                page->setView(view);
                flush();
                std::vector<double> costs, paintCosts;
                app.timedWidget = i ? page->findChild<QAbstractScrollArea *>()->viewport()
                                    : page->findChild<QWidget *>("cpuGraph");
                app.paintCount = 0;
                for (int j = 0; j < 101; ++j) {
                    const double usage = 20 + (j % 16);
                    view.usage = usage;
                    view.history.last().p = usage;
                    for (auto &cpu : view.cpus)
                        cpu.usage = usage;
                    app.paintUs = 0;
                    const double tick = threadCpuUs();
                    page->setView(view);
                    flush();
                    costs.push_back(threadCpuUs() - tick);
                    paintCosts.push_back(app.paintUs);
                }
                std::sort(costs.begin(), costs.end());
                std::sort(paintCosts.begin(), paintCosts.end());
                std::printf(
                    "%s %s setView through paint %.1f us, widget paint %.1f us (%d paints / 101 updates)\n",
                    qPrintable(preset), i ? "cores" : "total", costs[50], paintCosts[50], app.paintCount);
                app.timedWidget = nullptr;
            }
        }
    }
    return 0;
}
