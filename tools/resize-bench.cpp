// Resize benchmark: GUI-thread CPU per resize step while the window edge is
// dragged, with real system data. Build with -DPTM_BENCHMARKS=ON, run Release.
//
//   QT_QPA_PLATFORM=offscreen build/release/ptm-resize-bench [steps] [runs] [case]
//
// case: expanded-{vertical,horizontal,diagonal}, folded-{vertical,horizontal,diagonal},
// crossing, transitions or none (default: all), e.g. to run one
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
#include "aboutwindow.h"

#include <QApplication>
#include <QHash>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <QToolButton>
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
    QApplication app(argc, argv);
    const int steps = argc > 1 ? std::max(1, atoi(argv[1])) : 2000;
    const int runs = argc > 2 ? std::max(1, atoi(argv[2])) : 7;
    const QByteArray only = argc > 3 ? QByteArray(argv[3]) : QByteArray();

    PaintCounter paints;
    app.installEventFilter(&paints);
    About::AboutWindow window(About::systemPaths());
    window.show();
    settle(3000); // first sample, icons, fonts
    // The window opens collapsed at its minimum width. Widen it and open the
    // rail docked to learn the fold threshold (page minimum + expanded rail).
    const int opening = window.width();
    const int floor = window.minimumWidth();
    auto *toggle = window.findChild<QToolButton *>();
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
            if (action->shortcut() == QKeySequence("Ctrl+2"))
                cpu = action;
            if (action->shortcut() == QKeySequence("Ctrl+1"))
                apps = action;
        }
        pair("CPU + Applications", [&] { cpu->trigger(); }, [&] { apps->trigger(); });
    }
    return 0;
}
