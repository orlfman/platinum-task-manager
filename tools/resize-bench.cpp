// Resize benchmark: GUI-thread CPU per resize step while the window edge is
// dragged, with real system data. Build with -DPTM_BENCHMARKS=ON, run Release.
//
//   QT_QPA_PLATFORM=offscreen build/release/ptm-resize-bench [steps] [runs] [case]
//
// case: vertical, horizontal, diagonal or none (default: all), e.g. to run one
// case under `perf record -e cycles:u --user-callchains --call-graph dwarf`.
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
    window.resize(window.minimumWidth(), 400);
    flush();
    std::printf("window %dx%d, min width %d, %d steps x %d runs\n", window.width(), window.height(),
                window.minimumWidth(), steps, runs);

    const struct {
        const char *name;
        int dx, dy;
    } cases[] = {{"vertical", 0, 1}, {"horizontal", 1, 0}, {"diagonal", 1, 1}, {"none", 0, 0}};
    for (const auto &c : cases) {
        if (!only.isEmpty() && only != c.name) {
            continue;
        }
        paints.counts.clear();
        const auto r = drag(window, c.dx, c.dy, steps, runs);
        std::printf("%-10s %8.1f us/step (min %.1f, max %.1f)  = %5.2f %% GUI CPU at 120 steps/s\n", c.name,
                    r.median, r.min, r.max, r.median * 120 / 1e4);
        std::printf("           paints/step:");
        const double n = double(steps) * runs;
        for (auto it = paints.counts.cbegin(); it != paints.counts.cend(); ++it) {
            std::printf(" %s %.2f", it.key().constData(), it.value() / n);
        }
        std::printf("\n");
    }
    return 0;
}
