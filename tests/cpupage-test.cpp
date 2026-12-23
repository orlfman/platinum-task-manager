// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/aboutwindow.h"
#include "ui/labeltips_p.h"
#include "tools/cpu-presets.h"

#include <KColorScheme>

#include <QAbstractScrollArea>
#include <QFile>
#include <QAccessible>
#include <QDir>
#include <QTemporaryDir>
#include <sched.h>
#include <QFontDatabase>
#include <QHelpEvent>
#include <QGridLayout>
#include <QStackedWidget>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QToolTip>
#include <QTranslator>
#include <QtTest>

#include <cmath>
#include <fstream>
#include <sys/prctl.h>
#include <unistd.h>

using namespace About;
namespace
{
// Over a label's text, where its tooltip shows (labeltips_p.h); the
// centre of anything else.
QPoint textCenter(QWidget *widget)
{
    const auto *label = qobject_cast<QLabel *>(widget);
    return label ? labelTextArea(label).center() : widget->rect().center();
}

QLabel *valueLabel(CpuPage &page, const QString &name)
{
    for (auto *label : page.findChildren<QLabel *>())
        if (label->accessibleName() == name)
            return label;
    return nullptr;
}
struct TipCounter final : QObject {
    int tips = 0;
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip)
            ++tips;
        return false;
    }
};

void tip(QWidget *widget, QPoint p)
{
    QHelpEvent e(QEvent::ToolTip, p, widget->mapToGlobal(p));
    QApplication::sendEvent(widget, &e);
}

void writeScheme(const QString &path, const QByteArray &window, const QByteArray &view)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QByteArray scheme =
        "[ColorEffects:Inactive]\nEnable=true\nColor=0,0,0\nColorEffect=2\nColorAmount=0.30\n"
        "ContrastEffect=0\nIntensityEffect=0\n"
        "[ColorEffects:Disabled]\nColorEffect=0\nContrastEffect=0\nIntensityEffect=0\n"
        "[Colors:Window]\n" + window + "[Colors:View]\n" + view;
    QCOMPARE(file.write(scheme), scheme.size());
}

const QByteArray windowColors = "ForegroundNeutral=146,57,0\nForegroundNegative=153,0,38\n";
const QByteArray viewColors = "ForegroundNeutral=0,110,54\nForegroundNegative=74,12,162\n";

QPalette temperatureTestPalette(const QWidget &widget, QColor background, QColor ink)
{
    auto pal = widget.palette();
    for (const auto role : {QPalette::Window, QPalette::Base})
        pal.setColor(role, background);
    for (const auto role : {QPalette::WindowText, QPalette::Text})
        pal.setColor(role, ink);
    return pal;
}

double testContrast(QColor fg, QColor bg)
{
    const auto luminance = [](QColor color) {
        const auto linear = [](double channel) {
            return channel <= .04045 ? channel / 12.92 : std::pow((channel + .055) / 1.055, 2.4);
        };
        return .05 + .2126 * linear(color.redF()) + .7152 * linear(color.greenF()) + .0722 * linear(color.blueF());
    };
    const auto a = luminance(fg), b = luminance(bg);
    return std::max(a, b) / std::min(a, b);
}

QRect temperatureCell(QAbstractScrollArea *area, int column)
{
    const QFontMetrics small(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont).resolve(area->font()));
    const int origin = small.horizontalAdvance("GHz") + 10;
    const int columns = area->property("columnsPerRow").toInt();
    const int available = area->viewport()->width() - origin;
    const int left = origin + available * column / columns;
    const int right = origin + available * (column + 1) / columns;
    const int y = 2 * area->fontMetrics().height() + area->property("barHeight").toInt() + small.height();
    return {left, y, right - left, small.height()};
}

QImage temperaturePixels(QAbstractScrollArea *area, int column)
{
    const auto rect = temperatureCell(area, column);
    return area->viewport()->grab(rect).toImage();
}

bool hasInk(const QImage &image, QColor ink)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const auto pixel = image.pixelColor(x, y);
            if (std::abs(pixel.red() - ink.red()) <= 12 && std::abs(pixel.green() - ink.green()) <= 12
                && std::abs(pixel.blue() - ink.blue()) <= 12)
                return true;
        }
    }
    return false;
}
}
class CpuPageTest final : public QObject
{
    Q_OBJECT
private slots:
    void startup()
    {
        const auto normal = qApp->font();
        const auto reset = qScopeGuard([&] { qApp->setFont(normal); });
        AboutWindow w(systemPaths());
        QVERIFY(!w.findChild<CpuPage *>());
        const auto small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
        const int need = CpuPage::requiredWidth(normal, small, QThread::idealThreadCount());
        QVERIFY(w.minimumWidth() >= need);
        QCOMPARE(w.width(), w.minimumWidth());
        auto bigger = normal;
        bigger.setPixelSize(QFontInfo(normal).pixelSize() + 12);
        int before = w.minimumWidth();
        qApp->setFont(bigger);
        QTRY_VERIFY(w.minimumWidth() > before);
        int appMinimum = w.minimumWidth();
        bigger.setPixelSize(bigger.pixelSize() + 12);
        w.setFont(bigger);
        QTRY_VERIFY(w.minimumWidth() > appMinimum);
        QVERIFY(!w.findChild<CpuPage *>());
    }
    void emptyAndSwitch()
    {
        for (int i = 0; i < 2; ++i) {
            AboutWindow w(systemPaths());
            auto *page = Mockup::open(w);
            QVERIFY(page);
            w.show();
            w.activateWindow();
            auto buttons = page->findChildren<QPushButton *>();
            QVERIFY(buttons[0]->isChecked());
            for (auto name :
                { "Processor", "Usage", "Speed", "Cores", "Threads", "Load average" })
                QCOMPARE(valueLabel(*page, name)->text(), QString("Reading…"));
            for (auto name : {"Temperature", "Power", "P speed", "E speed"})
                QVERIFY(valueLabel(*page, name)->isHidden());
            QVERIFY(QTest::qWaitForWindowActive(&w));
            buttons[1]->click();
            QVERIFY(page->findChild<QAbstractScrollArea *>()->isVisible());
            QTest::keyClick(&w, Qt::Key_1, Qt::ControlModifier);
            QTRY_VERIFY(!page->isVisible());
            QTest::keyClick(&w, Qt::Key_3, Qt::ControlModifier);
            QTRY_VERIFY(page->isVisible());
        }
    }
    void liveAdapter()
    {
        MachineInfo machine;
        machine.cpuModel = "Fixture CPU";
        machine.cpuCores = 3;
        machine.cpuThreads = 4;
        machine.performanceCores = 2;
        machine.efficiencyCores = 1;
        machine.favoredCores = FavoredCpuInfo{};
        machine.favoredCores->cpus = {1};
        machine.favoredPClocks = {5500000, 3700000};
        machine.otherPClocks = {5400000, 3600000};
        machine.eClocks = {4700000, 3200000};
        CpuSnapshot sample;
        using Reason = CpuCoreTemperatureReason;
        sample.cpus = {{0, true, Reason::NotSampled, {}, {}, {}},
                       {1, false, Reason::NotSampled, {}, {}, {}},
                       {2, {}, Reason::NotSampled, {}, {}, {}}};
        sample.speed.mhz = 4120;
        sample.speed.plainMeanMHz = 2811;
        sample.speed.state = CpuSpeedState::Partial;
        sample.speed.busyCpus = 2;
        sample.speed.missingBusyClocks = 1;
        sample.speed.busiest = CpuClockReading{2, {}};
        sample.speed.highest = CpuClockReading{0, 5000};
        sample.packageTemperatures = {{0, 41}, {1, 45}};
        sample.hottestCoreCelsius = 50; // Package sensors take precedence.
        sample.power = CpuPowerReading{CpuPowerState::Available, CpuPowerReason::None, 18.3};
        sample.load = std::array{1.21, 0.98, 0.87};

        auto v = cpuPageView(&machine, &sample, 21.6, 0.5, true);
        QCOMPARE(v.processor, machine.cpuModel);
        QCOMPARE(v.usage, 21.6);
        QCOMPARE(v.pCapacity, 0.5);
        QCOMPARE(v.cores, 3);
        QCOMPARE(v.threads, 4);
        QCOMPARE(v.pCores, 2);
        QCOMPARE(v.eCores, 1);
        QCOMPARE(v.favored, QList<int>{1});
        QCOMPARE(v.offline, QList<int>{1});
        QVERIFY(v.onlineUnknown);
        QVERIFY(v.speed.state == CpuSpeedState::Partial && !v.reading);
        QCOMPARE(v.speed.mhz, 4120);
        QCOMPARE(v.speed.plainMeanMHz, 2811);
        QCOMPARE(v.speed.busiest->cpu, 2);
        QVERIFY(!v.speed.busiest->mhz);
        QCOMPARE(v.speed.highest->mhz, 5000);
        QCOMPARE(v.watts, 18.3);
        QVERIFY(v.powerReason == CpuPowerReason::None);
        QCOMPARE(v.load, sample.load);
        QCOMPARE(v.packages.size(), 2);
        QCOMPARE(v.packages[1].package, 1);
        QCOMPARE(v.packages[1].celsius, 45);
        QVERIFY(!v.hottestCore && v.temperatureReason == CpuTemperatureReason::None);
        QVERIFY(v.cpus.isEmpty());

        CpuPage page;
        page.show();
        page.setView(v);
        const auto hoverValue = [&](const char *name) {
            QToolTip::hideText();
            auto *label = valueLabel(page, name);
            tip(label, textCenter(label));
            return QToolTip::text();
        };
        QCOMPARE(valueLabel(page, "Temperature")->text(), QString("45 °C"));
        QVERIFY(hoverValue("Speed").contains("Busiest CPU 2: clock unavailable"));
        QVERIFY(hoverValue("Threads").contains("Online state unavailable"));
        QVERIFY(hoverValue("Temperature").contains("Package 1: 45 °C"));
        QVERIFY(hoverValue("Power").contains("Average package power"));
        for (quint64 other : {5400000, 5500000, 5600000}) {
            machine.otherPClocks.maxKHz = other;
            page.setView(cpuPageView(&machine, &sample, {}, {}, true));
            QCOMPARE(valueLabel(page, "Max clock")->text(),
                     other == 5600000 ? QString("5.6 GHz P · 4.7 GHz E") : QString("5.5 GHz P · 4.7 GHz E"));
            const auto details = hoverValue("Max clock");
            QVERIFY(details.contains("Favored P-cores:"));
            QVERIFY(details.contains("Other P-cores:"));
            QVERIFY(details.contains("E-core base clock:"));
        }
        machine.performanceCores.reset();
        machine.efficiencyCores.reset();
        machine.favoredPClocks = machine.otherPClocks = machine.eClocks = {};
        machine.plainClocks = {5200000, 3400000};
        sample.packageTemperatures.clear();
        sample.temperatureFromCore = true;
        sample.speed = {};
        sample.speed.state = CpuSpeedState::NoClocks;
        sample.power = CpuPowerReading{CpuPowerState::Unavailable, CpuPowerReason::Access, {}};
        v = cpuPageView(&machine, &sample, {}, {}, true);
        QCOMPARE(v.hottestCore, 50);
        QCOMPARE(v.speed.state, CpuSpeedState::NoClocks);
        QVERIFY(v.powerReason == CpuPowerReason::Access);
        page.setView(v);
        QCOMPARE(valueLabel(page, "Max clock")->text(), QString("5.2 GHz"));
        QVERIFY(hoverValue("Max clock").contains("Maximum:"));
        QVERIFY(!hoverValue("Max clock").contains("P-cores"));
        QVERIFY(hoverValue("Temperature").contains("Hottest core: 50 °C"));
        QVERIFY(valueLabel(page, "Power")->isHidden());
        machine.plainClocks = {};
        sample.temperatureFromCore = false;
        sample.temperatureReason = CpuTemperatureReason::ReadFailed;
        v = cpuPageView(&machine, &sample, 11., {}, false);
        QCOMPARE(v.usage, 11.);
        QVERIFY(!v.watts && !v.speed.mhz && v.speed.state == CpuSpeedState::NoDelta);
        QCOMPARE(v.powerPresence, CpuPowerPresence::Absent);
        page.setView(v);
        QVERIFY(valueLabel(page, "Max clock")->isHidden());
        QCOMPARE(valueLabel(page, "Temperature")->text(), QString("Unavailable"));
        QVERIFY(hoverValue("Temperature").contains("could not read CPU temperature"));
    }
    void livePerCoreAdapter()
    {
        const auto previous = QLocale();
        QLocale::setDefault(QLocale("en_US"));
        const auto reset = qScopeGuard([&] { QLocale::setDefault(previous); });
        using Reason = CpuCoreTemperatureReason;
        MachineInfo machine;
        const auto cpu = [](int id, int package, int core, int leader, int sibling, CpuKind kind) {
            CpuTopology t;
            t.cpu = id;
            t.packageId = package;
            t.coreId = core;
            t.siblingLeader = leader;
            t.siblingIndex = sibling;
            t.kind = kind;
            t.online = true;
            t.maxKHz = kind == CpuKind::Performance ? 5500000 : 4700000;
            t.favored = kind == CpuKind::Performance && leader == 0;
            return t;
        };
        machine.cpuTopology = {cpu(0, 0, 5, 0, 0, CpuKind::Performance),
                               cpu(2, 0, 4, 2, 0, CpuKind::Performance),
                               cpu(3, 0, 6, 3, 0, CpuKind::Efficiency),
                               cpu(4, 1, 5, 4, 0, CpuKind::Efficiency),
                               cpu(16, 0, 5, 0, 1, CpuKind::Performance),
                               cpu(32, 1, 6, 32, 0, CpuKind::Efficiency)};
        CpuSnapshot sample;
        sample.temperatureSensorsKnown = true;
        sample.hasTemperatureSensors = sample.hasCoreTemperatureSensors = true;
        sample.cpus = {{0, false, Reason::NotSampled, {}, {}, {}},
                       {1, true, Reason::NoCoreSensor, 5., {}, {}},
                       {2, true, Reason::NoCoreSensor, 12., 4134., {}},
                       {3, true, Reason::ReadFailed, 24., 2135., {}},
                       {4, true, Reason::None, 11., 3234., 39},
                       {16, true, Reason::None, {}, 4432., 52},
                       {32, {}, Reason::NotSampled, {}, {}, {}}};
        const auto view = cpuPageView(&machine, &sample, {}, {}, true, true);
        QCOMPARE(view.cpus.size(), 7);
        const auto &unknown = view.cpus[1];
        QCOMPARE(unknown.cpu, 1);
        QCOMPARE(unknown.type, CpuType::Plain);
        QVERIFY(!unknown.favored && !unknown.package && !unknown.core && !unknown.sibling && !unknown.maxMHz);
        QCOMPARE(unknown.usage, 5.);
        const auto &sibling = view.cpus[5];
        QCOMPARE(sibling.cpu, 16);
        QCOMPARE(sibling.type, CpuType::Performance);
        QVERIFY(sibling.favored && sibling.online == true);
        QCOMPARE(sibling.package, 0);
        QCOMPARE(sibling.core, 5);
        QCOMPARE(sibling.sibling, 1);
        QCOMPARE(sibling.siblingLeader, 0);
        QCOMPARE(sibling.maxMHz, 5500.);
        QCOMPARE(sibling.clockMHz, 4432.);
        QCOMPARE(sibling.temperature, 52.);
        QVERIFY(!sibling.usage); // First tick after returning online.
        const auto initial = cpuPageView(&machine, &sample, {}, {}, false, true, false);
        QVERIFY(!initial.cpus[2].usage && !initial.cpus[2].clockMHz && !initial.cpus[5].temperature);
        QCOMPARE(initial.cpus[2].temperatureReason, Reason::NotSampled);

        CpuPage page;
        page.resize(850, 400);
        page.show();
        page.setView(view);
        page.findChildren<QPushButton *>().at(1)->click();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *vp = area->viewport();
        const int origin = QFontMetrics(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont))
                               .horizontalAdvance("GHz") + 10;
        const auto columnTip = [&](int i) {
            tip(vp, QPoint(origin + (vp->width() - origin) * (2 * i + 1) / 14, 30));
            return QToolTip::text();
        };
        QVERIFY(columnTip(0).contains("CPU 0 · P-core · favored\nOffline"));
        QVERIFY(columnTip(0).contains("52 °C (package 0, core 5)\nTemperature shared with CPU 16"));
        QVERIFY(columnTip(1).startsWith("CPU 16 · P-core · favored"));
        QVERIFY(columnTip(1).contains("52 °C (package 0, core 5)"));
        QVERIFY(!columnTip(1).contains("shared with"));
        QVERIFY(columnTip(2).startsWith("CPU 2 · P-core"));
        QVERIFY(columnTip(2).contains("no sensor for this core"));
        QVERIFY(columnTip(3).contains("read failed"));
        QVERIFY(columnTip(4).contains("39 °C (package 1, core 5)"));
        QVERIFY(columnTip(5).contains("Online state unavailable"));
        QVERIFY(columnTip(6).startsWith("CPU 1\n"));
        QVERIFY(!columnTip(6).contains("package"));
        // #75: an online CPU a regular sample read without a clock says so;
        // before the first regular sample the clock is only not read yet.
        QVERIFY(columnTip(6).contains("Clock: unavailable (no clock reading)"));
        QVERIFY(columnTip(2).contains("Clock: 4,134 MHz"));
        page.setView(initial);
        QVERIFY2(columnTip(2).contains("Clock: —"), qPrintable(QToolTip::text()));
        QVERIFY(!columnTip(6).contains("unavailable (no clock reading)"));
        page.setView(view);

        sample.cpus[0] = {0, true, Reason::None, {}, 5543., 54};
        sample.cpus[5].coreCelsius = 54;
        page.setView(cpuPageView(&machine, &sample, {}, {}, true, true));
        QVERIFY(columnTip(0).contains("54 °C (package 0, core 5)"));
        QVERIFY(!columnTip(0).contains("shared with"));
        QVERIFY(columnTip(1).contains("54 °C (package 0, core 5)\nTemperature shared with CPU 0"));
        QVERIFY(area->property("numberRowsVisible").toBool());
        const auto first = temperaturePixels(area, 0);
        const auto siblingBefore = temperaturePixels(area, 1);
        sample.cpus[0].coreCelsius = sample.cpus[5].coreCelsius = 58;
        sample.cpus[0].usagePercent = 40.;
        page.setView(cpuPageView(&machine, &sample, {}, {}, true, true));
        QVERIFY(first != temperaturePixels(area, 0));
        QCOMPARE(siblingBefore, temperaturePixels(area, 1));
        QVERIFY(columnTip(0).contains("Usage: 40.0%"));
        QToolTip::hideText();
    }
    void fixedHistory()
    {
        CpuHistory history;
        for (int i = 0; i <= 70; ++i)
            history.append({2000 * i, double(i), {}, i == 70});
        QCOMPARE(history.size(), 60);
        QCOMPARE(history[0].timeMs, 22000);
        QCOMPARE(history.last().p, 70.);
        QVERIFY(history.last().breakBefore);
        history.append({259000, {}, {}, false});
        QCOMPARE(history.size(), 2);
        QCOMPARE(history[0].timeMs, 140000);
        QVERIFY(!history.last().p);
        history.append({262000, 12., {}, true});
        QCOMPARE(history.size(), 2);
        QCOMPARE(history[0].timeMs, 259000);
        QVERIFY(history.last().breakBefore);
    }
    void denseHistoryAndHover()
    {
        const auto end = cpuHistoryTimeMs();
        CpuHistory exact;
        for (int i = 240; i >= 0; --i)
            exact.append({end - i * 500, 42., 8., false, 500});
        QCOMPARE(exact.size(), 240);
        QCOMPARE(exact[0].timeMs, end - 119500);

        CpuHistory jittered;
        for (int i = 243; i >= 0; --i)
            jittered.append({end - i * 499, 42., 8., false, 500});
        QCOMPARE(jittered.size(), 241);
        QCOMPARE(jittered[0].timeMs, end - 240 * 499);
        QCOMPARE(jittered.last().timeMs, end);
        jittered.append({end + 120000, 10., {}, true, 5000});
        QCOMPARE(jittered.size(), 1);
        QVERIFY(jittered.last().breakBefore);

        CpuPage page(nullptr, &exact);
        page.setLocale(QLocale::c());
        page.resize(3001, 320);
        page.show();
        CpuSnapshot sample;
        page.setSampleView(&sample, 50., .5, end, true, false);
        auto *graph = page.findChild<QWidget *>("cpuGraph");
        const auto hoverAt = [&](int ageMs) {
            tip(graph, QPoint(qRound((1 - ageMs / 120000.) * (graph->width() - 1)), graph->height() / 3));
        };
        hoverAt(500);
        QVERIFY(QToolTip::text().startsWith("0.5 s ago: 50.0%"));
        hoverAt(1000);
        QVERIFY(QToolTip::text().startsWith("1.0 s ago: 50.0%"));

        auto view = Mockup::preset("plain-8");
        view.endTimeMs = end;
        view.history = {{end - 120000, 99., {}, false, 5000}, {end - 110000, 41., {}, false, 5000},
                        {end - 105000, 42., {}, false, 500}, {end - 104500, 43., {}, false, 500},
                        {end - 104000, {}, {}, false, 500}, {end - 103500, 45., {}, false, 500},
                        {end - 102000, 46., {}, true, 5000}, {end - 97000, 47., {}, false, 5000}};
        page.setView(view);
        QVERIFY(graph->accessibleDescription().contains("maximum 47.0%"));
        hoverAt(108000); // Older slow point keeps its 3 s radius.
        QVERIFY(QToolTip::text().contains("41.0%"));
        hoverAt(104850); // Fast point on the other side of the change.
        QVERIFY(QToolTip::text().contains("42.0%"));
        hoverAt(104120); // A missing point separates the two fast samples.
        QTRY_VERIFY(!QToolTip::isVisible());
        hoverAt(104530);
        QVERIFY(QToolTip::text().contains("43.0%"));
        hoverAt(103500);
        QVERIFY(QToolTip::text().contains("45.0%"));
        hoverAt(103230); // The new slow point can't snap across its break.
        QVERIFY(QToolTip::text().contains("45.0%"));
        hoverAt(103170);
        QTRY_VERIFY(!QToolTip::isVisible());
        hoverAt(102700);
        QVERIFY(QToolTip::text().contains("46.0%"));
        hoverAt(120000);
        QTRY_VERIFY(!QToolTip::isVisible());
    }

    void cachedLanguageAndLiveThreads()
    {
        class Translator : public QTranslator {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *source, const char *, int) const override
            {
                const QByteArray text(source);
                if (text == "Speed") return QStringLiteral("Vitesse");
                if (text == "Total") return QStringLiteral("Ensemble");
                if (text == "Per core") return QStringLiteral("Par cœur");
                if (text == "CPU usage over 2 minutes") return QStringLiteral("Activité CPU");
                if (text == "Offline CPUs: %1") return QStringLiteral("CPU hors ligne %1");
                if (text == "Current %1") return QStringLiteral("Actuel %1");
                if (text == "could not read CPU temperature") return QStringLiteral("lecture de température impossible");
                return {};
            }
        } translator;
        CpuPage page;
        page.setLocale(QLocale("en_US"));
        page.resize(850, 350);
        page.show();
        MachineInfo machine;
        machine.cpuModel = "Processor A";
        machine.cpuThreads = 2;
        machine.plainClocks.baseKHz = 3500000; // Base alone leaves Max clock hidden.
        page.setMachine(&machine);
        CpuSnapshot sample;
        sample.cpus = {{0, true, {}, {}, {}, {}}, {1, false, {}, {}, {}, {}}};
        sample.speed.mhz = 4321;
        sample.power = CpuPowerReading{CpuPowerState::Baseline, {}, {}};
        sample.temperatureSensorsKnown = sample.hasTemperatureSensors = true;
        sample.temperatureReason = CpuTemperatureReason::ReadFailed;
        page.setSampleView(&sample, 16.5, {}, 2000, true, false);
        auto *threads = valueLabel(page, "Threads");
        QCOMPARE(threads->text(), QString("2"));
        QVERIFY(valueLabel(page, "Max clock")->isHidden());
        QCoreApplication::processEvents();
        QCursor::setPos(threads->mapToGlobal(textCenter(threads)));
        QCoreApplication::processEvents();
        tip(threads, textCenter(threads));
        QVERIFY(QToolTip::text().contains("Offline CPUs: 1"));
        qApp->installTranslator(&translator);
        const auto remove = qScopeGuard([&] { qApp->removeTranslator(&translator); });
        QTRY_VERIFY(valueLabel(page, "Vitesse"));
        QCOMPARE(page.findChildren<QPushButton *>().at(0)->text(), QString("Ensemble"));
        QCOMPARE(page.findChildren<QPushButton *>().at(1)->text(), QString("Par cœur"));
        auto *graph = page.findChild<QWidget *>("cpuGraph");
        QCOMPARE(graph->accessibleName(), QString("Activité CPU"));
        QVERIFY(graph->accessibleDescription().contains("Actuel 16.5%"));
        QVERIFY2(QToolTip::text().contains("CPU hors ligne 1"), qPrintable(QToolTip::text()));

        page.setLocale(QLocale("fr_FR"));
        QCOMPARE(valueLabel(page, "Vitesse")->text(), QString("4,32 GHz"));
        QVERIFY(graph->accessibleDescription().contains("Actuel 16,5%"));
        auto font = page.font();
        font.setPointSize(font.pointSize() + 2);
        page.setFont(font);
        QCOMPARE(valueLabel(page, "Vitesse")->text(), QString("4,32 GHz"));
        QVERIFY2(QToolTip::text().contains("CPU hors ligne 1"), qPrintable(QToolTip::text()));

        sample.cpus[0].online.reset();
        sample.cpus[1].online.reset();
        page.setSampleView(&sample, {}, {}, 2500, true, false);
        QVERIFY(QToolTip::text().contains("Online state unavailable"));
        sample.cpus[0].online = true;
        sample.cpus[1].online = true;
        sample.cpus.push_back({4, false, {}, {}, {}, {}});
        page.setSampleView(&sample, {}, {}, 3000, true, false);
        QVERIFY(QToolTip::text().contains("CPU hors ligne 4"));
        QVERIFY(!QToolTip::text().contains("unavailable"));
        QCOMPARE(threads->text(), QString("2"));
        auto *temperature = valueLabel(page, "Temperature");
        tip(temperature, textCenter(temperature));
        QVERIFY(QToolTip::text().contains("lecture de température impossible"));
        QToolTip::hideText();
    }

    void firstSampleCorrectsOpeningWidth()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cpuDir = dir.filePath("sys/devices/system/cpu");
        QVERIFY(QDir().mkpath(cpuDir));
        QFile online(cpuDir + "/online");
        QVERIFY(online.open(QIODevice::WriteOnly));
        QCOMPARE(online.write("0-23"), 4);
        online.close();

        cpu_set_t original, single;
        QVERIFY(sched_getaffinity(0, sizeof(original), &original) == 0);
        CPU_ZERO(&single);
        int cpu = sched_getcpu();
        QVERIFY(cpu >= 0 && cpu < CPU_SETSIZE);
        CPU_SET(cpu, &single);
        QVERIFY(sched_setaffinity(0, sizeof(single), &single) == 0);
        const auto restore = qScopeGuard([&] { sched_setaffinity(0, sizeof(original), &original); });
        SystemPaths paths;
        paths.root = dir.path();
        AboutWindow window(paths);
        window.show();
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        const int need = CpuPage::requiredWidth(
            window.font(), QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont), 24);
        auto *stack = window.findChild<QStackedWidget *>();
        QTRY_VERIFY(stack->width() >= need);
        QCOMPARE(window.width(), window.minimumWidth());
        QVERIFY(!window.findChild<CpuPage *>());
        const int openingHeight = window.height();
        auto *page = Mockup::open(window);
        page->setView(Mockup::preset("this"));
        page->findChildren<QPushButton *>().at(1)->click();
        auto *area = page->findChild<QAbstractScrollArea *>();
        QTRY_VERIFY(area->property("numberRowsVisible").toBool());
        QCOMPARE(area->property("columnsPerRow").toInt(), 24);
        QCOMPARE(window.height(), openingHeight);
    }
    void columns()
    {
        CpuPage page;
        auto small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
        auto *area = page.findChild<QAbstractScrollArea *>();
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        for (auto preset : { "this", "many-128", "many-256" }) {
            auto view = Mockup::preset(preset);
            int n = view.cpus.size();
            page.resize(CpuPage::requiredWidth(page.font(), small, n), 320);
            page.setView(view);
            QTRY_COMPARE(area->property("columnsPerRow").toInt(), std::min(n, 32));
            QTRY_VERIFY(area->property("numberRowsVisible").toBool());
            if (n == 24) {
                page.resize(page.width(), page.minimumSizeHint().height());
                for (int i = 0; i < 10; ++i) {
                    QCoreApplication::processEvents();
                    QVERIFY(area->property("numberRowsVisible").toBool());
                    QCOMPARE(area->verticalScrollBar()->maximum(), 0);
                }
            }
            if (n > 32) {
                QTRY_VERIFY(area->verticalScrollBar()->maximum() > 0);
                area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
                QVERIFY(area->verticalScrollBar()->value() > 0);
            }
        }
        auto view = Mockup::preset("this");
        page.setView(view);
        area->setFixedWidth(332);
        QTRY_VERIFY(!area->property("numberRowsVisible").toBool());
        area->setFixedWidth(CpuPage::requiredWidth(page.font(), small, 24));
        QTRY_VERIFY(area->property("numberRowsVisible").toBool());
    }
    void usageLabelsFollowFill()
    {
        CpuPage page;
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *viewport = area->viewport();
        const auto small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
        const QFontMetrics smallMetrics(small);
        const int sh = smallMetrics.height();
        const int nh = area->fontMetrics().height();
        const int unitWidth = smallMetrics.horizontalAdvance("GHz") + 4;
        const int origin = unitWidth + 6;

        QPalette pal = page.palette();
        const QColor track(235, 238, 242), muted(165, 0, 0), lightHighlight(220, 220, 220);
        pal.setColor(QPalette::Window, Qt::white);
        pal.setColor(QPalette::Base, Qt::white);
        pal.setColor(QPalette::Text, Qt::black);
        pal.setColor(QPalette::PlaceholderText, muted);
        pal.setColor(QPalette::AlternateBase, track);
        pal.setColor(QPalette::Active, QPalette::Highlight, lightHighlight);
        pal.setColor(QPalette::Active, QPalette::HighlightedText, Qt::white);
        page.setPalette(pal);
        page.resize(CpuPage::requiredWidth(page.font(), small, 24), 370);
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto view = Mockup::preset("this");
        view.cpus[0].usage = 64;
        view.cpus[1].usage = 2;
        view.cpus[2].online = false;
        view.cpus[3].usage.reset();
        view.cpus[4].usage = 95;
        view.cpus[8].usage = 64;
        page.setView(view);
        QTRY_COMPARE(area->property("columnsPerRow").toInt(), 24);
        QVERIFY(area->property("numberRowsVisible").toBool());
        const auto capture = [&] {
            QImage image(viewport->size(), QImage::Format_RGB32);
            viewport->render(&image);
            return image;
        };
        const auto checkTrack = [&](const QImage &image, int col, int percent, const QColor &fill,
                                    const QColor &ink, const QString &label, bool inside) {
            const int h = area->property("barHeight").toInt();
            const int x = origin + (image.width() - origin) * col / 24;
            const int w = origin + (image.width() - origin) * (col + 1) / 24 - x;
            const int top = h - qRound(h * percent / 100.);
            QImage expected(w, h, QImage::Format_RGB32);
            expected.fill(track);
            QPainter painter(&expected);
            painter.fillRect(0, top, w, h - top, fill);
            painter.setFont(small);
            painter.setPen(ink);
            painter.drawText(QRect(0, inside ? top + 1 : top - sh, w, sh), Qt::AlignCenter, label);
            painter.end();
            const auto pixels = QRect(2, 0, w - 3, h);
            QCOMPARE(image.copy(pixels.translated(x, nh)), expected.copy(pixels));
        };
        const auto number = [](int n) { return QLocale().toString(n); };
        const auto light = capture();
        checkTrack(light, 0, 64, lightHighlight, Qt::black, number(64), true);
        checkTrack(light, 1, 2, lightHighlight, Qt::black, number(2), false);
        checkTrack(light, 2, 0, lightHighlight, muted, QStringLiteral("—"), false);
        checkTrack(light, 3, 0, lightHighlight, muted, QStringLiteral("—"), false);
        checkTrack(light, 4, 95, lightHighlight, Qt::black, number(95), true);
        checkTrack(light, 8, 64, QColor(148, 148, 148), Qt::black, number(64), true);

        const int clockY = 2 * nh + area->property("barHeight").toInt();
        QImage units(unitWidth, light.height(), QImage::Format_RGB32);
        units.fill(light.pixelColor(0, 0));
        QPainter labels(&units);
        labels.setPen(Qt::black);
        labels.setFont(small);
        labels.drawText(QRect(0, clockY, unitWidth, sh), Qt::AlignCenter, QStringLiteral("GHz"));
        labels.drawText(QRect(0, clockY + sh, unitWidth, sh), Qt::AlignCenter, QStringLiteral("°C"));
        labels.end();
        QCOMPARE(light.copy(0, 0, unitWidth, light.height()), units);

        // #77: Breeze's blue Highlight needs the dark palette ink at this font size.
        const QColor breezeHighlight(61, 174, 233), darkInk(35, 38, 41);
        pal.setColor(QPalette::Text, darkInk);
        pal.setColor(QPalette::Active, QPalette::Highlight, breezeHighlight);
        page.setPalette(pal);
        checkTrack(capture(), 0, 64, breezeHighlight, darkInk, number(64), true);
        const auto luminance = [](QColor color) {
            const auto linear = [](int channel) {
                const double s = channel / 255.;
                return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
            };
            return 0.2126 * linear(color.red()) + 0.7152 * linear(color.green()) + 0.0722 * linear(color.blue());
        };
        QVERIFY((luminance(breezeHighlight) + 0.05) / (luminance(darkInk) + 0.05) >= 4.5);

        const QColor darkHighlight(8, 8, 8);
        pal.setColor(QPalette::Active, QPalette::Highlight, darkHighlight);
        pal.setColor(QPalette::Active, QPalette::HighlightedText, darkInk);
        page.setPalette(pal);
        const auto dark = capture();
        checkTrack(dark, 0, 64, darkHighlight, Qt::white, number(64), true);
        checkTrack(dark, 8, 64, QColor(80, 80, 80), Qt::white, number(64), true);

        area->setFixedWidth(332);
        QTRY_VERIFY(!area->property("numberRowsVisible").toBool());
        view.cpus[3].usage = 0; // Same empty fill as the missing sample, but a different label.
        page.setView(view);
        const auto narrow = capture();
        view.cpus[3].usage.reset();
        page.setView(view);
        QCOMPARE(capture(), narrow);
    }
    void coreTextRefreshesAfterFontAndViewChanges()
    {
        CpuPage page;
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *viewport = area->viewport();
        const QFont small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
        const QFontMetrics sm(small);
        const int origin = sm.horizontalAdvance("GHz") + 10;
        auto pal = page.palette();
        pal.setColor(QPalette::Base, Qt::white);
        pal.setColor(QPalette::Window, Qt::white);
        pal.setColor(QPalette::Text, Qt::black);
        page.setPalette(pal);
        page.resize(1300, 420);
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto view = Mockup::preset("this");
        page.setView(view);
        QTRY_VERIFY(area->property("numberRowsVisible").toBool());

        const auto capture = [&] {
            QImage actual(viewport->size(), QImage::Format_RGB32);
            viewport->render(&actual);
            return actual;
        };
        const auto idRect = [&] {
            const int nh = area->fontMetrics().height();
            const int w = (viewport->width() - origin) / 24;
            return QRect(origin, nh + area->property("barHeight").toInt(), w, nh);
        };
        const auto checkId = [&] {
            const auto actual = capture();
            QImage expected = actual;
            const auto rect = idRect();
            QPainter painter(&expected);
            painter.fillRect(rect, Qt::white);
            painter.setPen(Qt::black);
            painter.setFont(area->font());
            painter.drawText(rect, Qt::AlignCenter, QLocale().toString(0));
            painter.end();
            QCOMPARE(actual.copy(rect), expected.copy(rect));
        };
        checkId();

        // Change the view's font directly so no page snapshot re-fills the cache.
        QFont larger = area->font();
        larger.setPixelSize(QFontInfo(larger).pixelSize() + 6);
        area->setFont(larger);
        checkId();

        const auto clockPixels = [&] {
            auto rect = idRect();
            rect.moveTop(rect.bottom() + 1);
            rect.setHeight(sm.height());
            return capture().copy(rect);
        };
        const auto oldClock = clockPixels();
        view.cpus[0].clockMHz = 5420;
        page.setView(view);
        QVERIFY(clockPixels() != oldClock);
        view.cpus[0].clockMHz = 800;
        page.setView(view);
        QCOMPARE(clockPixels(), oldClock);
    }
    void topologyAndHiddenUpdates()
    {
        CpuPage page;
        page.resize(CpuPage::requiredWidth(
                        page.font(), QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont), 32),
            320);
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto v = Mockup::preset("amd-32");
        page.setView(v);
        auto *accessible = QAccessible::queryAccessibleInterface(area);
        QVERIFY(accessible);
        auto rows = accessible->text(QAccessible::Description).split(u'\n');
        QCOMPARE(rows.size(), 32);
        QVERIFY(rows[0].startsWith("CPU 0,"));
        QVERIFY(rows[1].startsWith("CPU 16,"));
        QVERIFY(rows[2].startsWith("CPU 1,"));
        v.cpus[0].online = false;
        page.setView(v);
        QVERIFY(accessible->text(QAccessible::Description).startsWith("CPU 0, offline"));
        auto *speed = valueLabel(page, "Speed");
        const auto old = speed->text();
        page.hide();
        v.speed.mhz = 2923;
        page.setView(v);
        QCOMPARE(speed->text(), old);
        page.show();
        QCOMPARE(speed->text(), QString("2.92 GHz"));
    }
    void groupSpeeds()
    {
        using State = CpuSpeedState;
        const auto reset = qScopeGuard([] { QToolTip::hideText(); });
        CpuPage page;
        page.setLocale(QLocale("en_US"));
        page.resize(750, 420);
        page.show();
        CpuSnapshot sample;
        sample.pCapacity = .5;
        auto &p = sample.pSpeed.emplace();
        auto &e = sample.eSpeed.emplace();
        p.state = State::Busy;
        p.mhz = p.plainMeanMHz = 5210.;
        p.busiest = p.highest = CpuClockReading{4, 5210., CpuKind::Performance};
        e.state = State::BusyWithoutClocks;
        e.busiest = CpuClockReading{9, {}, CpuKind::Efficiency};
        sample.speed = p;
        sample.speed.busiest = e.busiest;
        auto refresh = [&] { page.setSampleView(&sample, 50., sample.pCapacity, 2000, true, false); };
        refresh();
        auto *combined = valueLabel(page, "Speed");
        auto *left = valueLabel(page, "P speed");
        auto *right = valueLabel(page, "E speed");
        QVERIFY(left && right && combined);
        QCOMPARE(left->text(), QString("5.21 GHz"));
        QCOMPARE(left->font(), combined->font());
        QCOMPARE(right->text(), QString("Unavailable"));
        tip(combined, QPoint(2, 2));
        QVERIFY(QToolTip::text().contains("Busiest CPU 9, E-core: clock unavailable"));
        QVERIFY(QToolTip::text().contains("Highest reported clock: CPU 4, P-core, 5,210 MHz"));
        tip(right, QPoint(2, 2));
        QVERIFY(QToolTip::text().startsWith("Unavailable (busy CPUs have no clock reading)"));
        QVERIFY(!QToolTip::text().contains("CPU 4"));
        TipCounter events;
        right->installEventFilter(&events);
        e.busyCpus = e.missingBusyClocks = 2;
        p.busyCpus = 1;
        refresh();
        QCOMPARE(events.tips, 0);
        e.state = State::Partial;
        e.missingBusyClocks = 1;
        e.mhz = e.plainMeanMHz = 4600.;
        e.highest = CpuClockReading{10, 4600., CpuKind::Efficiency};
        refresh();
        QCOMPARE(events.tips, 1);
        QCOMPARE(right->text(), QString("4.60 GHz"));
        QVERIFY(QToolTip::text().endsWith("1 of 2 busy CPUs had no clock\nBusiest CPU 9: clock unavailable"
                                         "\nHighest reported clock: CPU 10, 4,600 MHz"
                                         "\nMean of all reported clocks (includes idle CPUs): 4,600 MHz"));
        e.busyCpus = 3;
        refresh();
        QVERIFY(QToolTip::text().contains("1 of 3 busy CPUs"));
        const auto retained = QToolTip::text();
        CpuSnapshot seed;
        page.setSampleView(&seed, 50., .5, 2500, false, true);
        QCOMPARE(QToolTip::text(), retained);
        QCOMPARE(left->text(), QString("5.21 GHz"));
        QCOMPARE(right->text(), QString("4.60 GHz"));
        tip(left, QPoint(2, 2));
        QVERIFY(QToolTip::text().contains("Busiest CPU 4: 5,210 MHz"));
        QVERIFY(!QToolTip::text().contains("CPU 9"));
        TipCounter leftEvents;
        left->installEventFilter(&leftEvents);
        p.busyCpus = 2;
        p.mhz = 5210.25;
        e = {};
        refresh();
        QCOMPARE(leftEvents.tips, 0);
        QCOMPARE(right->text(), QString("—"));
        QVERIFY(right->isVisible());
        p.state = State::Idle;
        p.busiest.reset();
        refresh();
        QCOMPARE(leftEvents.tips, 1);
        QVERIFY(QToolTip::text().contains("Plain mean (no busy CPU)"));
        p.state = State::NoDelta;
        p.mhz.reset();
        refresh();
        QCOMPARE(leftEvents.tips, 2);
        p.state = State::IdleWithoutMeasuredClocks;
        refresh();
        QCOMPARE(leftEvents.tips, 2);
        sample.pCapacity.reset();
        refresh();
        QVERIFY(left->isHidden() && right->isHidden());
        QTRY_VERIFY(!QToolTip::isVisible());
    }

    void detailsGrid()
    {
        CpuPage page;
        page.resize(750, 420);
        page.show();
        QGridLayout *grid = nullptr;
        for (auto *layout : page.findChildren<QGridLayout *>())
            if (layout->indexOf(valueLabel(page, "Usage")) >= 0)
                grid = layout;
        QVERIFY(grid);
        auto *temperature = valueLabel(page, "Temperature");
        auto *power = valueLabel(page, "Power");
        const auto check = [&](QLabel *label, bool visible, int row, int column, int span) {
            QCOMPARE(label->isVisible(), visible);
            const int index = grid->indexOf(label);
            QCOMPARE(index >= 0, visible);
            if (!visible)
                return;
            int r, c, height, width;
            grid->getItemPosition(index, &r, &c, &height, &width);
            QCOMPARE(r, row);
            QCOMPARE(c, column);
            QCOMPARE(width, span);
            auto *caption = qobject_cast<QLabel *>(grid->itemAtPosition(row - 1, column)->widget());
            QVERIFY(caption && caption->isVisible());
            QCOMPARE(caption->text(), label->accessibleName());
        };
        for (bool temp : {false, true}) {
            for (bool watts : {false, true}) {
                for (bool split : {false, true, false}) {
                    auto view = Mockup::preset(split ? "this" : "plain-8");
                    view.hasTemperatureSensors = temp;
                    if (!watts) {
                        view.powerPresence = CpuPowerPresence::Absent;
                        view.powerReason = CpuPowerReason::Access;
                        view.watts.reset();
                    }
                    page.setView(view);
                    const int bottom = split ? 5 : 3;
                    check(valueLabel(page, "P speed"), split, 3, 0, 1);
                    check(valueLabel(page, "E speed"), split, 3, 1, 1);
                    check(temperature, temp, bottom, 0, watts ? 1 : 2);
                    check(power, watts, bottom, temp ? 1 : 0, temp ? 1 : 2);
                    QCOMPARE(grid->count(), 4 + 4 * split + 2 * temp + 2 * watts);
                }
            }
        }
    }

    void powerPresence()
    {
        const auto reset = qScopeGuard([] { QToolTip::hideText(); });
        CpuPage page;
        page.setLocale(QLocale::c());
        page.resize(750, 420);
        page.show();
        auto *label = valueLabel(page, "Power");
        auto *temperature = valueLabel(page, "Temperature");
        CpuSnapshot s;
        s.temperatureSensorsKnown = s.hasTemperatureSensors = true;
        auto refresh = [&](bool regular) { page.setSampleView(&s, {}, {}, 2000, regular, false); };
        refresh(false);
        QVERIFY(label->isHidden() && temperature->isHidden());
        s.power = CpuPowerReading{CpuPowerState::Baseline, {}, {}};
        refresh(false);
        QVERIFY(label->isVisible() && temperature->isVisible());
        QCOMPARE(label->text(), QString("—"));
        tip(label, QPoint(2, 2));
        QCOMPARE(QToolTip::text(), QString("Measuring package power"));
        s.power = CpuPowerReading{CpuPowerState::Available, {}, 18.3};
        refresh(true);
        QVERIFY(QToolTip::text().startsWith("18.3 W"));
        for (auto reason : {CpuPowerReason::Access, CpuPowerReason::NoInterface}) {
            s.power = CpuPowerReading{CpuPowerState::Unavailable, reason, {}};
            refresh(false);
            QVERIFY(label->isHidden() && temperature->isVisible());
            QTRY_VERIFY(!QToolTip::isVisible());
            page.setSampleView(nullptr, {}, {}, 2100, false, false);
            s.power.reset();
            refresh(false);
            QVERIFY(label->isHidden());
            s.power = CpuPowerReading{CpuPowerState::Baseline, {}, {}};
            refresh(true);
            QVERIFY(label->isVisible());
            QCOMPARE(label->text(), QString("—"));
            tip(label, QPoint(2, 2));
        }
        for (auto reason : {CpuPowerReason::ReadFailed, CpuPowerReason::IncompleteZones}) {
            s.power = CpuPowerReading{CpuPowerState::Unavailable, reason, {}};
            refresh(true);
            QVERIFY(label->isVisible());
            QCOMPARE(label->text(), QString("Unavailable (%1)").arg(cpuPowerReasonText(reason)));
            QCOMPARE(QToolTip::text(), label->text());
            page.setSampleView(nullptr, {}, {}, 3000, false, false);
            QVERIFY(label->isVisible());
        }
    }

    void preciseTooltips()
    {
        const auto reset = qScopeGuard([] { QToolTip::hideText(); });
        CpuPage page;
        page.setLocale(QLocale("en_US"));
        MachineInfo machine;
        machine.cpuModel = "Fixture CPU";
        page.setMachine(&machine);
        page.show();
        CpuSnapshot sample;
        auto &speed = sample.speed;
        speed.state = CpuSpeedState::Busy;
        speed.mhz = 3200;
        speed.clock.reason = CpuClockReason::Permission;
        const auto refresh = [&] { page.setSampleView(&sample, 50., {}, 2000, true, false); };
        refresh();
        auto *label = valueLabel(page, "Speed");
        QVERIFY(label);
        tip(label, textCenter(label));
        QVERIFY(QToolTip::text().contains("needs hardware counter access"));
        speed.clock.reason = CpuClockReason::AccessUnknown;
        refresh();
        QVERIFY(QToolTip::text().contains("can't check hardware counter access"));
        speed.clock.reason = CpuClockReason::Refused;
        refresh();
        QVERIFY(QToolTip::text().contains("this system refused hardware counters"));
        speed.clock.reason = CpuClockReason::Reference;
        refresh();
        QVERIFY(QToolTip::text().contains("reference clock unknown"));
        speed.clock = {};
        speed.clock.precise = true;
        speed.preciseCpus = 2;
        speed.onlineCpus = 3;
        refresh();
        QVERIFY(QToolTip::text().contains("APERF/MPERF"));
        QVERIFY(QToolTip::text().contains("2 of 3 CPUs"));
        ++speed.preciseCpus;
        refresh();
        QVERIFY(QToolTip::text().contains("3 of 3 CPUs"));
        speed = {};
        page.setSampleView(&sample, 50., {}, 2500, false, true);
        tip(label, textCenter(label));
        QVERIFY(QToolTip::text().contains("3 of 3 CPUs"));
        page.setSampleView(&sample, {}, {}, 3000, false, false);
        QVERIFY(!QToolTip::text().contains("APERF/MPERF"));
        sample.eSpeed.emplace();
        auto &e = *sample.eSpeed;
        e.clock.precise = true;
        e.state = CpuSpeedState::Idle;
        e.mhz = 2300.;
        e.onlineCpus = e.preciseCpus = 1;
        const auto group = [&] { page.setSampleView(&sample, 50., 0.5, 3500, true, false); };
        group();
        auto *elabel = valueLabel(page, "E speed");
        QVERIFY(elabel);
        tip(elabel, textCenter(elabel));
        QVERIFY(QToolTip::text().contains("Plain mean"));
        QVERIFY(QToolTip::text().contains("1 of 1 E-cores"));
        e.state = CpuSpeedState::IdleWithoutMeasuredClocks;
        e.mhz.reset();
        e.preciseCpus = 0;
        for (const auto &[cause, why] : {std::pair{CpuClockNote::TooIdle, "Too little activity"},
                                          {CpuClockNote::Restarting, "restarting on these cores"},
                                          {CpuClockNote::Failed, "Counter read failed"}}) {
            e.idleCause = cause;
            group();
            tip(elabel, textCenter(elabel));
            QVERIFY2(QToolTip::text().contains(why), qPrintable(QToolTip::text()));
        }
    }

    void speedTooltip()
    {
        using State = CpuSpeedState;
        const auto reset = qScopeGuard([] { QToolTip::hideText(); });
        CpuPage page;
        page.setLocale(QLocale("en_US"));
        MachineInfo machine;
        machine.cpuModel = "Fixture CPU";
        page.setMachine(&machine);
        page.show();
        CpuSnapshot sample;
        auto &speed = sample.speed;
        speed.state = State::Busy;
        speed.busyCpus = 2;
        speed.mhz = 3200;
        speed.plainMeanMHz = 4300;
        speed.highest = CpuClockReading{0, 5400};
        speed.busiest = CpuClockReading{1, 3200};
        const auto refresh = [&] { page.setSampleView(&sample, 50., {}, 2000, true, false); };
        refresh();
        auto *label = valueLabel(page, "Speed");
        QVERIFY(label);
        tip(label, textCenter(label));
        const QString weighted = "3,200 MHz\nLatest clock reading of each CPU, weighted by its busy time over the last interval. "
                                 "Can be far off when the load came in short bursts.";
        const QString clocks = "\nHighest reported clock: CPU 0, 5,400 MHz"
                               "\nMean of all reported clocks (includes idle CPUs): 4,300 MHz";
        const QString details = "\nBusiest CPU 1: 3,200 MHz" + clocks;
        QCOMPARE(QToolTip::text(), weighted + details);

        TipCounter counter;
        label->installEventFilter(&counter);
        speed.busyCpus = 3;
        refresh();
        QCOMPARE(counter.tips, 0);

        // Counts are visible only in Partial, even at the same displayed MHz.
        speed.state = State::Partial;
        speed.busyCpus = 2;
        speed.missingBusyClocks = 1;
        refresh();
        QCOMPARE(label->text(), QString("3.20 GHz"));
        QCOMPARE(QToolTip::text(), weighted + "\n1 of 2 busy CPUs had no clock" + details);
        speed.busyCpus = 3;
        refresh();
        QCOMPARE(QToolTip::text(), weighted + "\n1 of 3 busy CPUs had no clock" + details);
        speed.missingBusyClocks = 2;
        refresh();
        const auto partial = weighted + "\n2 of 3 busy CPUs had no clock" + details;
        QCOMPARE(QToolTip::text(), partial);

        CpuSnapshot seed;
        seed.speed.highest = CpuClockReading{2, 900};
        page.setSampleView(&seed, 50., {}, 2500, false, true);
        QCOMPARE(label->text(), QString("3.20 GHz"));
        QCOMPARE(QToolTip::text(), partial);
        tip(label, textCenter(label));
        QCOMPARE(QToolTip::text(), partial);

        speed.state = State::BusyWithoutClocks;
        speed.mhz.reset();
        speed.busyCpus = speed.missingBusyClocks = 1;
        speed.busiest->mhz.reset();
        refresh();
        QCOMPARE(label->text(), QString("Unavailable"));
        const QString noBusyClock = "Unavailable (busy CPUs have no clock reading)\nBusiest CPU 1: clock unavailable";
        QCOMPARE(QToolTip::text(), noBusyClock + clocks);
        counter.tips = 0;
        speed.busyCpus = speed.missingBusyClocks = 2;
        refresh();
        QCOMPARE(counter.tips, 0);
        speed.highest.reset();
        speed.plainMeanMHz.reset();
        refresh();
        QCOMPARE(QToolTip::text(), noBusyClock);

        speed = {};
        speed.state = State::NoClocks;
        refresh();
        QCOMPARE(label->text(), QString("Unavailable"));
        QCOMPARE(QToolTip::text(), QString("Unavailable (no clock readings)"));
        speed.state = State::NoDelta;
        refresh();
        QCOMPARE(label->text(), QString("—"));
        QCOMPARE(QToolTip::text(), QString("—"));
        speed.state = State::IdleWithoutMeasuredClocks;
        speed.highest = CpuClockReading{0, 5400};
        speed.plainMeanMHz = 4300;
        refresh();
        QCOMPARE(label->text(), QString("—"));
        QCOMPARE(QToolTip::text(), "—" + clocks);
        speed.state = State::Idle;
        speed.mhz = 4300;
        refresh();
        QCOMPARE(label->text(), QString("4.30 GHz"));
        QCOMPARE(QToolTip::text(), "4,300 MHz\nPlain mean (no busy CPU)" + clocks);
    }
    void stringsAndOwnership()
    {
        const auto previous = QLocale();
        QLocale::setDefault(QLocale("en_US"));
        const auto reset = qScopeGuard([&] {
            QLocale::setDefault(previous);
            QToolTip::hideText();
        });
        CpuPage page;
        page.resize(850, 330);
        page.show();
        auto v = Mockup::preset("this");
        page.setView(v);
        auto *speed = valueLabel(page, "Speed");
        QCOMPARE(speed->text(), QString("4.12 GHz"));
        QCOMPARE(valueLabel(page, "Load average")->text(), QString("1.21 · 0.98 · 0.87"));
        auto *area = page.findChild<QAbstractScrollArea *>();
        page.findChildren<QPushButton *>().at(1)->click();
        QCoreApplication::processEvents();
        auto *vp = area->viewport();
        int origin = QFontMetrics(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont))
                         .horizontalAdvance("GHz")
            + 10;
        int col = (vp->width() - origin) / 24;
        tip(vp, QPoint(origin + col + col / 2, 30));
        QVERIFY2(QToolTip::text().contains("Clock: 4,327 MHz (max 5,500 MHz)"), qPrintable(QToolTip::text()));
        QCOMPARE(QToolTip::text(),QString("CPU 1 · P-core · favored\nUsage: 41.3%\nClock: 4,327 MHz (max 5,500 MHz)\nTemperature: 52 °C (package 0, core 1)"));
        const int right=(2*origin+(vp->width()-origin)/24+(vp->width()-origin)*2/24+vp->fontMetrics().horizontalAdvance("1•"))/2;
        const int idY = vp->fontMetrics().height() + area->property("barHeight").toInt();
        tip(vp, QPoint(right - 1, idY + vp->fontMetrics().height() / 2));
        QCOMPARE(QToolTip::text(),QString("favored core: the scheduler prefers it for the busiest threads"));
        tip(vp,QPoint(origin+col+col/2,30));
        v.cpus[1].clockMHz = 4222;
        v.speed.mhz = 4765;
        page.setView(v);
        QVERIFY(QToolTip::text().contains("4,222 MHz"));
        // Change owner without a Leave, as can happen on a layout change.
        TipCounter oldOwner;
        vp->installEventFilter(&oldOwner);
        tip(speed, QPoint(2, 2));
        QVERIFY(QToolTip::text().contains("4,765 MHz"));
        v.speed.mhz = 4567;
        v.cpus[1].clockMHz = 4000;
        page.setView(v);
        QVERIFY(QToolTip::text().contains("4,567 MHz"));
        QCOMPARE(oldOwner.tips,0);
        page.setView(Mockup::preset("missing"));
        QVERIFY(valueLabel(page, "Power")->isHidden());
        QCOMPARE(speed->text(), QString("Unavailable"));
        page.setView(Mockup::preset("plain-8"));
        QVERIFY(valueLabel(page, "Favored")->isHidden());
        page.setView(v);
        page.setLocale(QLocale("de_DE"));
        QCOMPARE(speed->text(), QString("4,57 GHz"));
        QCOMPARE(valueLabel(page, "Load average")->text(), QString("1,21 · 0,98 · 0,87"));
    }
    void graphGaps()
    {
        CpuPage page;
        page.resize(700, 400);
        page.show();
        auto v = Mockup::preset("plain-8");
        v.history = { { 1, 55., { }, false }, { 40000, 55., { }, false }, { 80000, 55., { }, true },
            { 120000, 55., { }, false } };
        page.setView(v);
        QCoreApplication::processEvents();
        auto *graph = page.findChild<QWidget *>("cpuGraph");
        const auto plain = graph->grab().toImage();
        auto pixel = [](const QImage &im, double x, double y) {
            return im.pixelColor(int(im.width() * x), int(im.height() * y));
        };
        QVERIFY(pixel(plain, .2, .89) != pixel(plain, .5, .89));
        QCOMPARE(pixel(plain, .2, .89), pixel(plain, .8, .89));
        auto *legend = page.findChildren<QLabel *>().value(0);
        for (auto *label : page.findChildren<QLabel *>())
            if (label->text() == "E-cores")
                legend = label;
        QVERIFY(legend && legend->isHidden());
        v.pCapacity = .33;
        for (auto &pt : v.history)
            pt.e = 5;
        page.setView(v);
        QVERIFY(legend->isVisible());
        QCoreApplication::processEvents();
        const auto hybrid = graph->grab().toImage();
        // The capacity line is rounded in logical coordinates before painting.
        const auto line = qRound(.67 * (graph->height() - 1)) * hybrid.devicePixelRatio();
        int dashes = 0;
        for (int x = hybrid.width() * 0.4; x < hybrid.width() * 0.6; ++x) {
            const auto ink = graph->palette().color(QPalette::Text);
            dashes += hybrid.pixelColor(x, qFloor(line)) == ink || hybrid.pixelColor(x, qCeil(line)) == ink;
        }
        QVERIFY(dashes > 0 && dashes < hybrid.width() / 5);
        QVERIFY(graph->accessibleDescription().contains("maximum 60"));
    }
    // A stretched readout shows its tooltip only over its text: the empty
    // width beside it shows none and closes an open tip, which a refresh
    // then doesn't bring back (user report, 2026-12-17).
    void tooltipsOnlyOverText()
    {
        CpuPage page;
        page.resize(1000, 600);
        page.show();
        page.setView(Mockup::preset("this"));
        QCoreApplication::processEvents();
        auto *speed = valueLabel(page, "Speed");
        QVERIFY(speed && speed->isVisible());
        const auto area = labelTextArea(speed);
        QVERIFY2(speed->width() > area.width() + 40, "Speed is stretched wider than its text");
        const QPoint gap(speed->width() - 2, speed->height() / 2);
        QVERIFY(!area.contains(gap));
        QToolTip::hideText();
        QTRY_VERIFY(!QToolTip::isVisible());
        tip(speed, gap);
        QVERIFY(!QToolTip::isVisible());
        tip(speed, area.center());
        QVERIFY(QToolTip::isVisible());
        QVERIFY(!QToolTip::text().isEmpty());
        tip(speed, gap);
        QTRY_VERIFY(!QToolTip::isVisible());
        page.setView(Mockup::preset("this"));
        QCoreApplication::processEvents();
        QVERIFY(!QToolTip::isVisible());

        // Moving off the text closes an open tip without waiting for a rest
        // (#348). Offscreen, only points on its 800-pixel screen get mouse
        // events.
        const auto screen = speed->screen()->geometry();
        if (screen.contains(speed->mapToGlobal(area.center())) && screen.contains(speed->mapToGlobal(gap))) {
            tip(speed, area.center());
            QVERIFY(QToolTip::isVisible());
            QTest::mouseMove(speed, area.center());
            QTest::mouseMove(speed, gap);
            QTest::qWait(400);
            QVERIFY(!QToolTip::isVisible());
        } else {
            QVERIFY(QGuiApplication::platformName() == QStringLiteral("offscreen"));
        }
    }

    // Load average explained in plain words on the caption and the
    // numbers (user, 2026-12-17): live values, this machine's thread
    // count, refreshed while open, explanation alone without values.
    void loadAverageTooltip()
    {
        CpuPage page;
        page.setLocale(QLocale::c());
        page.resize(1000, 600);
        page.show();
        auto v = Mockup::preset("this");
        v.reading = false;
        v.load = std::array{0.99, 0.65, 0.31};
        v.threads = 24;
        page.setView(v);
        QCoreApplication::processEvents();
        auto *value = valueLabel(page, "Load average");
        QLabel *caption = nullptr;
        for (auto *label : page.findChildren<QLabel *>())
            if (label != value && label->text() == QStringLiteral("Load average"))
                caption = label;
        QVERIFY(value && caption);
        QCOMPARE(value->text(), QString("0.99 · 0.65 · 0.31"));
        // Wait out the previous tip's fade, so its text can't pass for this one.
        const auto hover = [](QWidget *widget, QPoint pos) {
            QToolTip::hideText();
            if (!QTest::qWaitFor([] { return !QToolTip::isVisible(); }))
                return QStringLiteral("previous tip still visible");
            tip(widget, pos);
            return QToolTip::isVisible() ? QToolTip::text() : QString();
        };
        for (auto *label : {static_cast<QWidget *>(value), static_cast<QWidget *>(caption)}) {
            const auto text = hover(label, textCenter(label));
            QVERIFY2(text.startsWith(QStringLiteral("<qt>")), qPrintable(text));
            QVERIFY(text.contains(QStringLiteral("How busy your CPU has been")));
            QVERIFY(text.contains(QStringLiteral("0.99 over the last minute<br>0.65 over the last 5 minutes<br>"
                                                 "0.31 over the last 15 minutes")));
            QVERIFY(text.contains(QStringLiteral("1.00 means one task&#x27;s worth"))
                    || text.contains(QStringLiteral("1.00 means one task's worth")));
            QVERIFY(text.contains(QStringLiteral("If the first number is the biggest")));
            QVERIFY(text.contains(QStringLiteral("can run 24 tasks at once")));
            QVERIFY(text.contains(QStringLiteral("Above 24, tasks queue up")));
            QVERIFY(text.contains(QStringLiteral("busy disk, not a busy CPU")));
        }
        // An open tip follows a new reading on both labels.
        for (auto *label : {static_cast<QWidget *>(value), static_cast<QWidget *>(caption)}) {
            QVERIFY(!hover(label, textCenter(label)).isEmpty());
            v.load = std::array{2.5, 1.25, 0.5};
            page.setView(v);
            QVERIFY(QToolTip::text().contains(QStringLiteral("2.50 over the last minute")));
            v.load = std::array{0.99, 0.65, 0.31};
            page.setView(v);
        }

        // No reading: the explanation without values; one thread: singular.
        v.load.reset();
        v.threads = 1;
        page.setView(v);
        const auto alone = hover(value, textCenter(value));
        QVERIFY(alone.contains(QStringLiteral("How busy your CPU has been")));
        QVERIFY(!alone.contains(QStringLiteral("over the last minute")));
        QVERIFY(alone.contains(QStringLiteral("can run one task at once")));
        QVERIFY(!alone.contains(QStringLiteral("1 tasks")));
        QToolTip::hideText();
    }

    void activePaletteColors()
    {
        CpuPage page;
        QPalette pal = page.palette();
        const QColor active(0x00, 0x88, 0xff);
        const QColor inactive(0xcc, 0xcc, 0xcc);
        pal.setColor(QPalette::Active, QPalette::Highlight, active);
        pal.setColor(QPalette::Inactive, QPalette::Highlight, inactive);
        pal.setCurrentColorGroup(QPalette::Inactive);
        page.setPalette(pal);
        page.resize(700, 360);
        page.show();
        page.setView(Mockup::preset("this"));
        QCoreApplication::processEvents();
        QLabel *mark = nullptr;
        for (auto *label : page.findChildren<QLabel *>()) {
            if (label->text() == QStringLiteral("■")) {
                mark = label;
                break;
            }
        }
        QVERIFY(mark);
        QCOMPARE(mark->palette().color(QPalette::Active, QPalette::WindowText), active);
        page.findChildren<QPushButton *>().at(1)->click();
        QCoreApplication::processEvents();
        auto *area = page.findChild<QAbstractScrollArea *>();
        QPalette vpPal = area->viewport()->palette();
        vpPal.setColor(QPalette::Active, QPalette::Highlight, active);
        vpPal.setColor(QPalette::Inactive, QPalette::Highlight, inactive);
        vpPal.setCurrentColorGroup(QPalette::Inactive);
        area->viewport()->setPalette(vpPal);
        const QImage img = area->viewport()->grab().toImage();
        bool foundActive = false;
        for (int y = 0; y < img.height() && !foundActive; ++y)
            for (int x = 0; x < img.width(); ++x)
                if (img.pixelColor(x, y) == active) {
                    foundActive = true;
                    break;
                }
        QVERIFY2(foundActive, "Per-core P-core bar should use Active Highlight even when palette is Inactive");
    }
    void resizedBeforeFirstSampleUpdatesMinimum()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cpuDir = dir.filePath("sys/devices/system/cpu");
        QVERIFY(QDir().mkpath(cpuDir));
        QFile online(cpuDir + "/online");
        QVERIFY(online.open(QIODevice::WriteOnly));
        QCOMPARE(online.write("0-23"), 4);
        online.close();

        cpu_set_t original, single;
        QVERIFY(sched_getaffinity(0, sizeof(original), &original) == 0);
        CPU_ZERO(&single);
        int cpu = sched_getcpu();
        QVERIFY(cpu >= 0 && cpu < CPU_SETSIZE);
        CPU_SET(cpu, &single);
        QVERIFY(sched_setaffinity(0, sizeof(single), &single) == 0);
        const auto restore = qScopeGuard([&] { sched_setaffinity(0, sizeof(original), &original); });

        SystemPaths paths;
        paths.root = dir.path();
        AboutWindow window(paths);
        window.show();
        // Resize away from the opening size before the first sample arrives.
        window.resize(window.width() + 20, window.height());
        QTRY_COMPARE(window.steadyStateCounters().machineInfoTransfers, 1);
        const int need = CpuPage::requiredWidth(
            window.font(), QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont), 24);
        QTRY_VERIFY2(window.minimumWidth() >= need,
                     qPrintable(QString("minimumWidth %1 < requiredWidth %2").arg(window.minimumWidth()).arg(need)));
    }
    void perCorePolishAndWrappedBars()
    {
        CpuPage page;
        QPalette pal = page.palette();
        pal.setColor(QPalette::Base, Qt::white);
        pal.setColor(QPalette::Window, Qt::white);
        pal.setColor(QPalette::Text, Qt::black);
        pal.setColor(QPalette::PlaceholderText, QColor(0xcc, 0x00, 0x00));
        pal.setColor(QPalette::Mid, QColor(0x00, 0xaa, 0x00));
        page.setPalette(pal);
        page.resize(850, 340);
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto v = Mockup::preset("this");
        v.cpus[0].online = false;
        page.setView(v);
        QCoreApplication::processEvents();
        const QImage img = area->viewport()->grab().toImage();
        // #62 item 1: divider (green Mid) must have clear background pixels before "E-cores" text (black).
        int dividerX = -1;
        for (int x = 1; x < img.width(); ++x) {
            if (img.pixelColor(x, 2) == QColor(0x00, 0xaa, 0x00)) {
                dividerX = x;
                break;
            }
        }
        QVERIFY2(dividerX > 0, "Could not locate P/E divider line");
        // At fractional scale the logical 1 px divider may cover two pixels.
        while (dividerX + 1 < img.width() && img.pixelColor(dividerX + 1, 2) == QColor(0x00, 0xaa, 0x00))
            ++dividerX;
        QVERIFY(dividerX + 1 < img.width());
        const int nh = qRound(page.fontMetrics().height() * img.devicePixelRatio());
        int touching = 0;
        for (int y = 0; y < nh; ++y) {
            const QColor c = img.pixelColor(dividerX + 1, y);
            if (c.red() < 200 || c.green() < 200 || c.blue() < 200)
                ++touching;
        }
        QCOMPARE(touching, 0);
        // #62 item 3: offline CPU 0 must not dim the unit labels (leftmost column) with PlaceholderText (red).
        const int unitW = QFontMetrics(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont))
                              .horizontalAdvance("GHz")
            + 4;
        int blackUnitPixels = 0, redUnitPixels = 0;
        for (int y = nh; y < img.height(); ++y) {
            for (int x = 0; x < qRound(unitW * img.devicePixelRatio()); ++x) {
                const QColor c = img.pixelColor(x, y);
                if (c.red() > 150 && c.green() < 60 && c.blue() < 60)
                    ++redUnitPixels;
                else if (c.red() < 80 && c.green() < 80 && c.blue() < 80)
                    ++blackUnitPixels;
            }
        }
        QVERIFY2(blackUnitPixels > 0, "Expected unit labels in normal Text color");
        QCOMPARE(redUnitPixels, 0);
        // #62 item 4: requiredWidth for 256 CPUs accounts for 3-digit IDs ("255•") when normal font is wider.
        QFont bigNormal = page.font();
        bigNormal.setPixelSize(18);
        QFont tinySmall = page.font();
        tinySmall.setPixelSize(8);
        const int w32 = CpuPage::requiredWidth(bigNormal, tinySmall, 32);
        const int w256 = CpuPage::requiredWidth(bigNormal, tinySmall, 256);
        const int sb = QApplication::style()->pixelMetric(QStyle::PM_ScrollBarExtent);
        QVERIFY2(w256 - sb > w32,
                 qPrintable(QString("Expected 256-CPU cell width > 32-CPU cell width (w32=%1, w256-sb=%2)")
                                .arg(w32)
                                .arg(w256 - sb)));
        // #64: wrapped rows (128/256 CPUs) get a minimum bar height of at least 2 text lines.
        auto v256 = Mockup::preset("many-256");
        page.setView(v256);
        QCoreApplication::processEvents();
        QVERIFY2(area->property("barHeight").toInt() >= 2 * page.fontMetrics().height(),
                 qPrintable(QString("Wrapped barHeight %1 < 2 * normalHeight %2")
                                .arg(area->property("barHeight").toInt())
                                .arg(2 * page.fontMetrics().height())));
    }
    void temperatureDetailsSeverityAndResets()
    {
        using State = CpuTemperatureState;
        using Source = CpuTemperatureLimitSource;
        const auto path = qApp->property("KDE_COLOR_SCHEME_PATH");
        const auto restore = qScopeGuard([&] {
            QToolTip::hideText();
            qApp->setProperty("KDE_COLOR_SCHEME_PATH", path);
        });
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto scheme = dir.filePath("fixture.colors");
        writeScheme(scheme, windowColors, viewColors);
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", scheme);

        CpuPage page;
        page.setPalette(temperatureTestPalette(page, Qt::white, Qt::black));
        page.resize(700, 350);
        page.show();
        auto *label = valueLabel(page, "Temperature");
        const auto ink = [&] { return label->palette().color(QPalette::Active, QPalette::WindowText); };
        const auto text = [&] {
            tip(label, textCenter(label));
            return QToolTip::text();
        };
        const auto normal = page.palette().color(QPalette::Active, QPalette::WindowText);
        const QColor orange(146, 57, 0), red(153, 0, 38);
        const CpuTemperatureLimits chip{85, 105, Source::Chip};
        const CpuTemperatureLimits stricter{70, 85, Source::Chip};
        const CpuTemperatureLimits derived{85, 100, Source::Derived};
        auto view = Mockup::preset("this");
        QCOMPARE(ink(), normal);
        view.packages = {{0, 88, CpuTemperatureKind::Package, chip, State::High},
                         {1, 104, CpuTemperatureKind::Package, chip, State::High}};
        page.setView(view);
        QCOMPARE(label->text(), QString("104 °C"));
        QCOMPARE(ink(), orange);
        QCOMPARE(label->accessibleDescription(), QString("High"));
        QCOMPARE(text(), QString("Package 0: 88 °C (high)\nPackage 1: 104 °C (high)\nHigh 85 °C · critical 105 °C"));
        view.packages[0].limits = stricter;
        view.packages[0].state = State::Critical;
        page.setView(view);
        QCOMPARE(label->text(), QString("104 °C"));
        QCOMPARE(ink(), red);
        QCOMPARE(label->accessibleDescription(), QString("Critical"));
        QCOMPARE(text(), QString("Package 0: 88 °C (critical; high 70 °C, critical 85 °C)\n"
                                 "Package 1: 104 °C (high; high 85 °C, critical 105 °C)"));
        view.packages[0].limits = {72, 86, Source::Chip};
        page.setView(view);
        QVERIFY(QToolTip::text().contains("high 72 °C, critical 86 °C"));
        view.packages = {{0, 88, CpuTemperatureKind::Package, derived, State::High}};
        page.setView(view);
        QVERIFY(text().endsWith("High 85 °C (derived) · critical 100 °C"));

        view.packages.clear();
        view.hottestCore = 94;
        view.coreTemperatureFallback = CpuTemperatureFallback{
            {0, 94, chip, State::High}, CpuCoreTemperature{5, 86, stricter, State::Critical}};
        page.setView(view);
        QCOMPARE(label->text(), QString("94 °C"));
        QCOMPARE(ink(), red);
        QCOMPARE(text(), QString("Hottest core: 94 °C (high; high 85 °C, critical 105 °C)\n"
                                 "Core 5: 86 °C (critical; high 70 °C, critical 85 °C)"));
        view.coreTemperatureFallback->moreSevere.reset();
        page.setView(view);
        QCOMPARE(ink(), orange);
        QCOMPARE(text(), QString("Hottest core: 94 °C (high)\nHigh 85 °C · critical 105 °C"));

        const auto warning = view;
        view.packages = {{0, 40, CpuTemperatureKind::Package, chip, State::Normal}};
        view.hottestCore.reset();
        view.coreTemperatureFallback.reset();
        page.setView(view);
        QCOMPARE(ink(), normal);
        QVERIFY(label->accessibleDescription().isEmpty());

        page.setView(warning);
        QCOMPARE(ink(), orange);
        view = warning;
        view.temperatureReason = CpuTemperatureReason::ReadFailed;
        page.setView(view);
        QCOMPARE(label->text(), QString("Unavailable"));
        QCOMPARE(ink(), normal);
        QVERIFY(label->accessibleDescription().isEmpty());
        QCOMPARE(text(), QString("Unavailable (could not read CPU temperature)"));

        page.setView(warning);
        view = warning;
        view.reading = true;
        page.setView(view);
        QCOMPARE(label->text(), QString("Reading…"));
        QCOMPARE(ink(), normal);
        QVERIFY(label->accessibleDescription().isEmpty());

        page.setView(warning);
        view = warning;
        view.hottestCore.reset();
        view.coreTemperatureFallback.reset();
        page.setView(view);
        QCOMPARE(label->text(), QString("—"));
        QCOMPARE(ink(), normal);
        QVERIFY(label->accessibleDescription().isEmpty());

        page.setView(warning);
        view = warning;
        view.hasTemperatureSensors = false;
        page.setView(view);
        QVERIFY(label->isHidden());
        QCOMPARE(ink(), normal);
        QVERIFY(label->accessibleDescription().isEmpty());
    }

    void temperaturePerCoreColoursAndWords()
    {
        using State = CpuTemperatureState;
        const auto path = qApp->property("KDE_COLOR_SCHEME_PATH");
        const auto restore = qScopeGuard([&] {
            QToolTip::hideText();
            qApp->setProperty("KDE_COLOR_SCHEME_PATH", path);
        });
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto scheme = dir.filePath("fixture.colors");
        writeScheme(scheme, windowColors, viewColors);
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", scheme);

        CpuPage page;
        auto pal = temperatureTestPalette(page, Qt::white, Qt::black);
        pal.setColor(QPalette::PlaceholderText, QColor(70, 70, 70));
        page.setPalette(pal);
        page.resize(1250, 400);
        page.show();
        page.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&page));
        auto *area = page.findChild<QAbstractScrollArea *>();
        page.findChildren<QPushButton *>().at(1)->click();
        auto view = Mockup::preset("smt-hybrid");
        view.cpus[0].temperature = 88;
        view.cpus[1].temperature = 105;
        view.cpus[2].temperature.reset();
        view.cpus[2].temperatureReason = CpuCoreTemperatureReason::ReadFailed;
        view.cpus[9].online = false;
        page.setView(view);
        QTRY_VERIFY(area->property("numberRowsVisible").toBool());
        QCOMPARE(area->property("columnsPerRow").toInt(), 32);
        const auto sibling = temperaturePixels(area, 1);
        const auto offline = temperaturePixels(area, 3);
        const auto missing = temperaturePixels(area, 4);
        const auto normal = temperaturePixels(area, 0);

        view.cpus[0].temperatureState = State::High;
        view.cpus[1].temperatureState = State::Critical;
        view.cpus[2].temperatureState = State::Critical; // Even stale states cannot colour a missing value.
        page.setView(view);
        const QColor high(0, 110, 54), critical(74, 12, 162);
        QVERIFY(hasInk(temperaturePixels(area, 0), high));
        QVERIFY(hasInk(temperaturePixels(area, 2), critical));
        QVERIFY(temperaturePixels(area, 0) != normal);
        QCOMPARE(temperaturePixels(area, 1), sibling);
        QCOMPARE(temperaturePixels(area, 3), offline);
        QCOMPARE(temperaturePixels(area, 4), missing);
        const auto hover = [&](int column) {
            const auto cell = temperatureCell(area, column);
            tip(area->viewport(), {cell.center().x(), 20});
            return QToolTip::text();
        };
        QVERIFY(hover(0).contains("Temperature: 88 °C (high; package 0, core 0)"));
        QVERIFY(hover(1).contains("Temperature: 88 °C (high; package 0, core 0)\nTemperature shared with CPU 0"));
        QVERIFY(hover(3).contains("Temperature: 105 °C (critical; package 0, core 1)\nTemperature shared with CPU 1"));
        auto *accessible = QAccessible::queryAccessibleInterface(area);
        QVERIFY(accessible);
        const auto rows = accessible->text(QAccessible::Description).split(u'\n');
        QVERIFY(rows[0].contains("temperature 88 °C, high"));
        QVERIFY(rows[1].contains("temperature 88 °C, high, shared with CPU 0"));
        QVERIFY(rows[3].contains("temperature 105 °C, critical, shared with CPU 1"));

        area->setFixedWidth(300);
        QTRY_VERIFY(!area->property("numberRowsVisible").toBool());
        QVERIFY(!hasInk(area->viewport()->grab().toImage(), high));
    }

    void temperatureFocusAndPalette()
    {
        const auto path = qApp->property("KDE_COLOR_SCHEME_PATH");
        const auto restore = qScopeGuard([&] { qApp->setProperty("KDE_COLOR_SCHEME_PATH", path); });
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto first = dir.filePath("first.colors");
        const auto second = dir.filePath("second.colors");
        writeScheme(first, windowColors, viewColors);
        writeScheme(second, viewColors, windowColors);
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", first);

        CpuPage page;
        page.setPalette(temperatureTestPalette(page, Qt::white, Qt::black));
        page.resize(1200, 400);
        const auto view = Mockup::preset("temp-high");
        page.setView(view);
        page.show();
        page.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&page));
        page.findChildren<QPushButton *>().at(1)->click();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *label = valueLabel(page, "Temperature");
        const auto ink = [&] { return label->palette().color(QPalette::WindowText); };
        const auto neutral = [](QPalette::ColorGroup group, KColorScheme::ColorSet set) {
            return KColorScheme(group, set).foreground(KColorScheme::NeutralText).color();
        };
        const auto activeWindow = neutral(QPalette::Active, KColorScheme::Window);
        const auto inactiveWindow = neutral(QPalette::Inactive, KColorScheme::Window);
        const auto activeView = neutral(QPalette::Active, KColorScheme::View);
        const auto inactiveView = neutral(QPalette::Inactive, KColorScheme::View);
        QVERIFY(activeWindow != inactiveWindow && activeView != inactiveView);
        QCOMPARE(ink(), activeWindow);
        QVERIFY(hasInk(temperaturePixels(area, 1), activeView));

        struct PaintCounter : QObject {
            int count = 0;
            bool eventFilter(QObject *, QEvent *event) override
            {
                if (event->type() == QEvent::Paint)
                    ++count;
                return false;
            }
        } paints;
        area->viewport()->installEventFilter(&paints);
        // A different .colors file is available, but focus alone must use the original cache.
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", second);
        QWidget other;
        other.show();
        other.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        QVERIFY(!page.isActiveWindow());
        QTRY_VERIFY(paints.count > 0);
        QCOMPARE(label->palette().currentColorGroup(), QPalette::Inactive);
        QCOMPARE(ink(), inactiveWindow);
        const auto inactivePixels = temperaturePixels(area, 1);
        QVERIFY(hasInk(inactivePixels, inactiveView));
        QVERIFY(!hasInk(inactivePixels, activeView));

        auto pal = page.palette();
        pal.setColor(QPalette::Base, QColor(253, 253, 253));
        pal.setColor(QPalette::Window, QColor(254, 254, 254));
        page.setPalette(pal);
        page.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&page));
        QCOMPARE(ink(), activeView);
        QVERIFY(hasInk(temperaturePixels(area, 1), activeWindow));
    }

    void temperatureContrast_data()
    {
        QTest::addColumn<QColor>("window");
        QTest::addColumn<QColor>("base");
        QTest::addColumn<QColor>("normal");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<bool>("lowContrast");
        QTest::newRow("breeze-light") << QColor(239, 240, 241) << QColor(255, 255, 255)
                                     << QColor(35, 38, 41) << false << false;
        QTest::newRow("breeze-dark") << QColor(32, 35, 38) << QColor(20, 22, 24)
                                    << QColor(252, 252, 252) << true << false;
        QTest::newRow("low-contrast-to-black") << QColor(215, 215, 215) << QColor(220, 220, 220)
                                              << QColor(194, 194, 194) << false << true;
        QTest::newRow("low-contrast-to-white") << QColor(35, 35, 35) << QColor(40, 40, 40)
                                              << QColor(60, 60, 60) << true << true;
    }

    void temperatureContrast()
    {
        QFETCH(QColor, window);
        QFETCH(QColor, base);
        QFETCH(QColor, normal);
        QFETCH(bool, dark);
        QFETCH(bool, lowContrast);
        const auto path = qApp->property("KDE_COLOR_SCHEME_PATH");
        const auto restore = qScopeGuard([&] { qApp->setProperty("KDE_COLOR_SCHEME_PATH", path); });
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto scheme = dir.filePath("breeze-colours.colors");
        const QColor orange(246, 116, 0), red(218, 68, 83);
        const QByteArray colours = lowContrast
            ? "ForegroundNeutral=170,139,120\nForegroundNegative=148,108,110\n"
            : "ForegroundNeutral=246,116,0\nForegroundNegative=218,68,83\n";
        writeScheme(scheme, colours, colours);
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", scheme);

        CpuPage page;
        auto pal = temperatureTestPalette(page, window, normal);
        const QColor disabled = dark && !lowContrast ? normal
            : dark ? QColor(62, 62, 62) : QColor(160, 160, 160);
        pal.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        page.setPalette(pal);
        page.resize(1200, 400);
        page.show();
        page.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&page));
        auto *label = valueLabel(page, "Temperature");
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto viewPalette = area->viewport()->palette();
        viewPalette.setColor(QPalette::Base, base);
        area->viewport()->setPalette(viewPalette); // The View background differs from the Window background.
        page.findChildren<QPushButton *>().at(1)->click();
        for (const auto &preset : { "temp-high", "temp-critical" }) {
            const bool high = preset == QByteArray("temp-high");
            page.setView(Mockup::preset(preset));
            const auto ink = label->palette().color(QPalette::Active, QPalette::WindowText);
            QVERIFY2(testContrast(ink, window) >= 4.5, qPrintable(ink.name()));
            const auto dimmed = label->palette().color(QPalette::Disabled, QPalette::WindowText);
            const double cap = std::min(4.5, testContrast(disabled, window));
            QVERIFY(testContrast(dimmed, window) <= cap + 0.00001);
            QVERIFY(testContrast(dimmed, window) >= cap - 0.13);

            const auto pixels = temperaturePixels(area, high ? 1 : 4);
            double best = 1;
            for (int y = 0; y < pixels.height(); ++y)
                for (int x = 0; x < pixels.width(); ++x)
                    best = std::max(best, testContrast(pixels.pixelColor(x, y), base));
            QVERIFY2(best >= 4.5, qPrintable(QString::number(best)));
            if (!lowContrast) {
                if (high && dark) {
                    QCOMPARE(ink, orange);
                    QVERIFY(hasInk(pixels, orange));
                } else {
                    QVERIFY(ink != (high ? orange : red));
                }
            }
        }
    }

    void temperatureLanguageAndLocale()
    {
        struct Translator : QTranslator {
            bool isEmpty() const override { return false; }
            QString translate(const char *, const char *word, const char *, int) const override
            {
                const QByteArray text(word);
                if (text == "high") return QStringLiteral("élevée");
                if (text == "High") return QStringLiteral("Élevée");
                if (text == "High %1 °C · critical %2 °C") return QStringLiteral("Élevée %1 °C · critique %2 °C");
                return {};
            }
        } translator;
        CpuPage page;
        page.resize(1200, 400);
        page.setView(Mockup::preset("temp-high"));
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto *label = valueLabel(page, "Temperature");
        auto *area = page.findChild<QAbstractScrollArea *>();
        QCoreApplication::processEvents();
        tip(label, textCenter(label));
        QVERIFY(QToolTip::text().contains("(high)"));
        QVERIFY(qApp->installTranslator(&translator));
        const auto restore = qScopeGuard([&] {
            qApp->removeTranslator(&translator);
            QToolTip::hideText();
        });
        QTRY_COMPARE(label->accessibleDescription(), QString("Élevée"));
        QVERIFY(QToolTip::text().contains("(élevée)"));
        QVERIFY(QToolTip::text().contains("Élevée 85 °C · critique 105 °C"));
        page.setLocale(QLocale("ar_EG"));
        QVERIFY(QToolTip::text().contains(page.locale().toString(85)));
        const auto cell = temperatureCell(area, 1);
        tip(area->viewport(), {cell.center().x(), 20});
        QVERIFY(QToolTip::text().contains("(élevée; package"));
        QVERIFY(QToolTip::text().contains(page.locale().toString(85)));
        auto *accessible = QAccessible::queryAccessibleInterface(area);
        QVERIFY(accessible && accessible->text(QAccessible::Description).contains(", élevée"));
    }

    void temperatureDetails()
    {
        CpuPage page;
        page.resize(850, 400);
        page.show();
        MachineInfo machine;
        machine.cpuModel = "Fixture CPU";
        page.setMachine(&machine);
        page.setSampleView(nullptr, {}, {}, 1000, false, false);
        auto *temperature = valueLabel(page, "Temperature");
        auto *power = valueLabel(page, "Power");
        QVERIFY(power->isHidden() && temperature->isHidden());
        CpuSnapshot sample;
        sample.power = CpuPowerReading{CpuPowerState::Baseline, {}, {}};
        page.setSampleView(&sample, {}, {}, 1500, false, false);
        QLabel *temperatureCaption = nullptr;
        QGridLayout *grid = nullptr;
        for (auto *layout : page.findChildren<QGridLayout *>()) {
            if (layout->indexOf(power) >= 0)
                grid = layout;
        }
        QVERIFY(grid);
        temperatureCaption = qobject_cast<QLabel *>(grid->itemAtPosition(2, 0)->widget());
        QCOMPARE(temperatureCaption->text(), QString("Temperature"));
        QCOMPARE(temperature->text(), QString("Reading…"));
        QVERIFY(temperature->isVisible() && temperatureCaption->isVisible());
        QCOMPARE(grid->itemAtPosition(3, 1)->widget(), power);

        sample.temperatureSensorsKnown = sample.hasTemperatureSensors = true;
        sample.packageTemperatures = {{0, 41, CpuTemperatureKind::Node}};
        page.setSampleView(&sample, {}, {}, 2000, true, false);
        QCOMPARE(temperature->text(), QString("41 °C"));
        tip(temperature, textCenter(temperature));
        QCOMPARE(QToolTip::text(), QString("Node 0: 41 °C\nLimits not reported by this processor; using 80 °C and 95 °C"));

        sample.packageTemperatures.push_back({3, 57, CpuTemperatureKind::Node});
        page.setSampleView(&sample, {}, {}, 3000, true, false);
        QCOMPARE(temperature->text(), QString("57 °C"));
        tip(temperature, textCenter(temperature));
        QCOMPARE(QToolTip::text(), QString("Node 0: 41 °C\nNode 3: 57 °C\n"
                                           "These aren't NUMA nodes.\n"
                                           "Limits not reported by this processor; using 80 °C and 95 °C"));

        sample.packageTemperatures.clear();
        sample.temperatureReason = CpuTemperatureReason::ReadFailed;
        page.setSampleView(&sample, {}, {}, 4000, true, false);
        QVERIFY(temperature->isVisible() && temperatureCaption->isVisible());
        QCOMPARE(temperature->text(), QString("Unavailable"));
        tip(temperature, textCenter(temperature));
        QCOMPARE(QToolTip::text(), QString("Unavailable (could not read CPU temperature)"));
        QVERIFY(QToolTip::isVisible());

        sample.temperatureReason = CpuTemperatureReason::None;
        sample.hasTemperatureSensors = false;
        page.setSampleView(&sample, {}, {}, 5000, true, false);
        QVERIFY(temperature->isHidden() && temperatureCaption->isHidden());
        QCOMPARE(grid->itemAtPosition(3, 0)->widget(), power);
        QTRY_VERIFY(!QToolTip::isVisible());
        page.setSampleView(nullptr, {}, {}, 6000, false, false);
        QVERIFY(temperature->isHidden() && temperatureCaption->isHidden());
        QCOMPARE(grid->itemAtPosition(3, 0)->widget(), power);

        sample.hasTemperatureSensors = true;
        sample.packageTemperatures = {{0, 39}};
        page.setSampleView(&sample, {}, {}, 7000, true, false);
        QVERIFY(temperature->isVisible() && temperatureCaption->isVisible());
        QCOMPARE(grid->itemAtPosition(3, 1)->widget(), power);
        QCOMPARE(temperature->text(), QString("39 °C"));
        page.setSampleView(nullptr, {}, {}, 8000, false, false);
        QVERIFY(temperature->isVisible() && temperatureCaption->isVisible());
    }

    void perCoreWithoutSensors()
    {
        CpuPage page;
        const auto small = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
        page.resize(CpuPage::requiredWidth(page.font(), small, 32) + 32, 370);
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *viewport = area->viewport();
        auto *views = page.findChild<QStackedWidget *>();
        const QFontMetrics metrics(small);
        const int sh = metrics.height();
        const int unitWidth = metrics.horizontalAdvance("GHz") + 4;
        const int origin = unitWidth + 6;
        auto view = Mockup::preset("smt-hybrid");
        view.cpus[0].usage = 2;
        view.cpus[8].online = false;
        page.setView(view);
        QTRY_COMPARE(area->property("columnsPerRow").toInt(), 32);
        QVERIFY(area->property("numberRowsVisible").toBool());
        const int minimum = views->minimumHeight();
        const int heightWithSensors = area->property("barHeight").toInt();
        const int col = (viewport->width() - origin) / 32;
        tip(viewport, QPoint(origin + col + col / 2, 23));
        QVERIFY(QToolTip::text().contains("Temperature shared with CPU 0"));

        view.hasCoreTemperatureSensors = false;
        page.setView(view);
        QCOMPARE(views->minimumHeight(), minimum);
        QCOMPARE(area->property("barHeight").toInt(), heightWithSensors + sh);
        auto *accessible = QAccessible::queryAccessibleInterface(area);
        QVERIFY(accessible);
        QCOMPARE(accessible->text(QAccessible::Name), QString("Per core CPU usage and clock"));
        const auto description = accessible->text(QAccessible::Description);
        QVERIFY(description.contains("usage") && description.contains("clock") && description.contains("offline"));
        QVERIFY(!description.contains("temperature") && !description.contains("shared with"));
        tip(viewport, QPoint(origin + col / 2, 23));
        QVERIFY(QToolTip::text().contains("Clock:"));
        QVERIFY(!QToolTip::text().contains("Temperature"));
        tip(viewport, QPoint(origin + col + col / 2, 23));
        QVERIFY(QToolTip::text().contains("Offline"));
        QVERIFY(!QToolTip::text().contains("Temperature") && !QToolTip::text().contains("shared with"));

        // A two-row paint would draw °C and the readings below the new GHz row, outside the graph.
        // Check the actual label and data pixels with an oversized render target.
        QImage actual(viewport->size() + QSize(0, sh), QImage::Format_RGB32);
        actual.fill(viewport->palette().color(QPalette::Window));
        viewport->render(&actual);
        const int clockY = 2 * area->fontMetrics().height() + area->property("barHeight").toInt();
        QImage expected(unitWidth, sh, QImage::Format_RGB32);
        expected.fill(actual.pixelColor(0, 0));
        QPainter painter(&expected);
        painter.setFont(small);
        painter.setPen(area->palette().color(QPalette::Text));
        painter.drawText(QRect(0, 0, unitWidth, sh), Qt::AlignCenter, QStringLiteral("GHz"));
        painter.end();
        QCOMPARE(actual.copy(0, clockY, unitWidth, sh), expected);
        QImage blank(origin + col, 2, QImage::Format_RGB32);
        blank.fill(actual.pixelColor(0, 0));
        QCOMPARE(actual.copy(0, clockY + sh, blank.width(), blank.height()), blank);

        // At a forced short viewport, in-bar usage still reserves two small lines.
        const int usageRoom = 2 * sh + 1; // UsagePadding is 2.
        area->setFixedHeight(2 * area->fontMetrics().height() + sh + usageRoom);
        QTRY_COMPARE(area->property("barHeight").toInt(), usageRoom);
        area->setFixedWidth(160);
        QTRY_VERIFY(!area->property("numberRowsVisible").toBool());
        QToolTip::hideText();
    }

    void roundedClockTooltip()
    {
        const auto previous = QLocale();
        QLocale::setDefault(QLocale("en_US"));
        const auto reset = qScopeGuard([&] {
            QLocale::setDefault(previous);
            QToolTip::hideText();
        });
        QTemporaryDir fixture;
        QVERIFY(fixture.isValid());
        SystemPaths paths;
        paths.root = fixture.path();
        const auto cpufreq = paths.path(QStringLiteral("sys/devices/system/cpu/cpu0/cpufreq"));
        QVERIFY(QDir().mkpath(cpufreq));
        QFile clock(cpufreq + QStringLiteral("/scaling_cur_freq"));
        QVERIFY(clock.open(QIODevice::WriteOnly));
        QCOMPARE(clock.write("3699600\n"), 8);
        clock.close();

        MachineInfo machine;
        CpuTopology cpu;
        cpu.online = true;
        machine.cpuTopology.append(cpu);
        CpuCollector collector(paths, machine);
        const auto *sample = collector.sample(CpuSamplePart::Clocks);
        QVERIFY(sample);

        CpuPage page;
        page.resize(850, 400);
        page.setView(cpuPageView(&machine, sample, {}, {}, true, true));
        page.show();
        page.findChildren<QPushButton *>().at(1)->click();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *viewport = area->viewport();
        const int origin = QFontMetrics(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont))
                               .horizontalAdvance("GHz") + 10;
        const int columns = area->property("columnsPerRow").toInt();
        tip(viewport, QPoint(origin + (viewport->width() - origin) / (2 * columns), 30));
        QVERIFY2(QToolTip::text().contains("Clock: 3,700 MHz"), qPrintable(QToolTip::text()));
        auto changed = *sample;
        for (const auto &[note, text] : {std::pair{CpuClockNote::Precise, "APERF/MPERF"},
                                         {CpuClockNote::TooIdle, "Too idle for an interval clock"},
                                         {CpuClockNote::Failed, "Precise clock unavailable this interval"}}) {
            changed.cpus[0].clockNote = note;
            page.setView(cpuPageView(&machine, &changed, {}, {}, true, true));
            QVERIFY2(QToolTip::text().contains(text), qPrintable(QToolTip::text()));
        }
    }

    void tooltipAndLabelFormatting()
    {
        const auto previous = QLocale();
        QLocale::setDefault(QLocale("en_US"));
        const auto reset = qScopeGuard([&] {
            QLocale::setDefault(previous);
            QToolTip::hideText();
        });
        CpuPage page;
        page.resize(850, 340);
        page.show();
        // #63 item 2: Max clock tooltip has no duplicate 5,500 MHz line on hybrid with favored cores.
        auto v = Mockup::preset("this");
        page.setView(v);
        QCoreApplication::processEvents();
        auto *maxClock = valueLabel(page, "Max clock");
        QVERIFY(maxClock);
        tip(maxClock, QPoint(2, 2));
        QCOMPARE(QToolTip::text().count("5,500 MHz"), 1);
        QVERIFY(QToolTip::text().contains("5,400 MHz"));
        QVERIFY(QToolTip::text().contains("4,700 MHz"));
        QVERIFY(QToolTip::text().contains("3,700 MHz"));
        QVERIFY(QToolTip::text().contains("3,200 MHz"));
        // #63 item 3: single favored CPU formats as "CPU 1", not "CPUs 1".
        v.favored = { 1 };
        page.setView(v);
        QCOMPARE(valueLabel(page, "Favored")->text(), QString("CPU 1"));
        // #63 item 1: unavailable temperature has no "(package, core)" suffix.
        page.setView(Mockup::preset("missing"));
        page.findChildren<QPushButton *>().at(1)->click();
        QCoreApplication::processEvents();
        auto *area = page.findChild<QAbstractScrollArea *>();
        auto *vp = area->viewport();
        int origin = QFontMetrics(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont))
                         .horizontalAdvance("GHz")
            + 10;
        int col = (vp->width() - origin) / 24;
        tip(vp, QPoint(origin + col / 2, 30));
        QVERIFY2(QToolTip::text().contains("Temperature: unavailable (no sensor for this core)"),
                 qPrintable(QToolTip::text()));
        QVERIFY2(!QToolTip::text().contains("(package"), qPrintable(QToolTip::text()));
    }
};
static bool enforceTestIsolation()
{
    if (::prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) != 0 || ::geteuid() == 0)
        return false;
    std::ifstream status("/proc/self/status");
    unsigned fields = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("CapEff:") || line.starts_with("CapPrm:") || line.starts_with("CapAmb:")) {
            if (line.substr(7).find_first_not_of("0\t ") != std::string::npos)
                return false;
            ++fields;
        }
    }
    return fields == 3;
}

int main(int argc, char **argv)
{
    if (!enforceTestIsolation())
        return 1;
    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi, true);
    CpuPageTest tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "cpupage-test.moc"
