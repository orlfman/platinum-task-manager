// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu/gpupage.h"
#include "ui/graphhover_p.h"
#include "ui/memorysize_p.h"
#include "tools/gpu-preset.h"
#include <QComboBox>
#include <QLabel>
#include <QPainter>
#include <QToolTip>
#include <QTranslator>
#include <QtTest>

using namespace About;
using namespace Qt::StringLiterals;
using V = GpuValueState;
using S = GpuState;
using Preview = Mockup::GpuPreview;

class GpuPageTest : public QObject
{
    Q_OBJECT
    static GpuSnapshot sample(int tick, S state = S::Active)
    {
        auto s = Preview::sample(0);
        s.time.boottime = std::chrono::seconds(tick * 2);
        s.state = state;
        return s;
    }
    static void cards(GpuPage &p, int count = 1, QString driver = u"amdgpu"_s)
    {
        GpuInfo card;
        card.name = QString(300, 'W');
        card.driver = driver;
        p.setCards(QList<GpuInfo>(count, card));
        p.resize(516, 550);
        p.show();
        QApplication::processEvents();
    }
    static QLabel *value(GpuPage &p, QString name)
    {
        return p.findChild<QLabel *>(u"gpu"_s + name);
    }
    static QWidget *plot(GpuPage &p, int i)
    {
        return p.findChild<QWidget *>(u"gpuPlot%1"_s.arg(i));
    }
private Q_SLOTS:
    void firstVisitWithHistory()
    {
        for (bool absent : {false, true}) {
            GpuInfo card;
            card.driver = u"amdgpu"_s;
            GpuStore store;
            store.prepareCards({card});
            auto s = sample(1);
            if (absent)
                s.videoPercent.state = s.dedicatedTotal.state = V::Absent;
            store.apply(s, 2000, true);
            s.time.boottime += std::chrono::milliseconds(3800);
            store.apply(s, 2000, true);
            const auto &h = store.history(0);
            QCOMPARE(h.size(), 2);
            QVERIFY(!h.last().breakBefore);
            QCOMPARE(gpuPointAt(h, 5800, 3800), &h[0]);
            store.stop(0);
            s.time.boottime += std::chrono::milliseconds(3800);
            store.apply(s, 2000, true);
            QVERIFY(!gpuPointAt(h, 9600, 7600));
            GpuPage p(store);
            p.showCards();
            p.resize(516, 550);
            p.show();
            QApplication::processEvents();
            QCOMPARE(plot(p, 1)->isVisible(), !absent);
            QCOMPARE(plot(p, 2)->isVisible(), !absent);
            if (!absent) {
                const auto scale = readableSize(ByteSize{s.dedicatedTotal.value}, p.locale());
                const auto labels = plot(p, 2)->parentWidget()->findChildren<QLabel *>();
                QVERIFY(std::ranges::any_of(labels, [&](auto *label) { return label->text() == scale; }));
                QVERIFY(h.last().values[2]);
            }
        }
    }

    void historyOnly()
    {
        GpuStore store;
        GpuPage p(store);
        p.setLocale(QLocale::c());
        cards(p);
        auto first = sample(0);
        first.generation = 1;
        p.apply(first, 2000);
        const auto text = value(p, u"Usage"_s)->text();
        p.stop(true);
        p.hide();
        QApplication::processEvents();
        struct Watch final : QObject {
            int events = 0;
            bool eventFilter(QObject *, QEvent *e) override
            {
                events += e->type() == QEvent::Paint || e->type() == QEvent::LayoutRequest
                    || e->type() == QEvent::LanguageChange;
                return false;
            }
        } watch;
        p.installEventFilter(&watch);
        const auto labels = p.findChildren<QLabel *>();
        QStringList before;
        for (auto *label : labels) {
            label->installEventFilter(&watch);
            before << label->text() << label->toolTip();
        }
        for (auto *widget : p.findChildren<QWidget *>())
            widget->installEventFilter(&watch);
        for (int i = 1; i <= 70; ++i) {
            auto s = sample(i);
            s.generation = 1;
            s.usagePercent.value = 14;
            s.limitUw = s.sharedUsed = {};
            p.apply(s, 2000, true);
        }
        QApplication::processEvents();
        QCOMPARE(watch.events, 0);
        QStringList after;
        for (auto *label : labels)
            after << label->text() << label->toolTip();
        QCOMPARE(after, before);
        const auto &history = p.history(0);
        QCOMPARE(history.size(), 60);
        QCOMPARE(history[0].timeMs, 22000);
        for (int i = 0; i < history.size(); ++i) {
            QVERIFY(!history[i].breakBefore);
            QCOMPARE(history[i].values[0].value_or(0), 14);
        }
        // Force display from the remembered snapshot before the first full tick.
        QEvent language(QEvent::LanguageChange);
        QApplication::sendEvent(&p, &language);
        QCOMPARE(value(p, u"Usage"_s)->text(), text);
        p.show();
        auto back = sample(71);
        back.generation = 1;
        p.apply(back, 2000);
        QApplication::processEvents();
        QVERIFY(!history.last().breakBefore);
        auto *g = plot(p, 0);
        const QPoint pos(g->width() / 2, 10);
        QHelpEvent hover(QEvent::ToolTip, pos, g->mapToGlobal(pos));
        QApplication::sendEvent(g, &hover);
        QVERIFY(QToolTip::text().contains(u"14%"));
        p.stop(true);
        QTRY_VERIFY(!QToolTip::isVisible());

        auto replacement = sample(72);
        replacement.generation = 2;
        p.apply(replacement, 2000, true);
        QCOMPARE(history.size(), 1);
        QVERIFY(history.last().breakBefore);
        QApplication::sendEvent(&p, &language);
        QVERIFY(value(p, u"Status"_s)->isHidden());
        QCOMPARE(value(p, u"Usage"_s)->text(), u"—"_s);
        replacement.generation = 3;
        p.apply(replacement, 2000);
        QCOMPARE(history.size(), 1);
    }

    void historyExcluded()
    {
        for (auto driver : {u"i915"_s, u"xe"_s, u"amdgpu"_s, u"nvidia"_s}) {
            GpuStore store;
            GpuPage p(store);
            cards(p, 1, driver);
            if (driver == u"nvidia") {
                QVERIFY(!p.canRecord());
                continue;
            }
            for (auto source : {IntelSource::Whole, IntelSource::Apps}) {
                if (p.intelCard()) {
                    p.choose(source);
                    p.applyChoice();
                }
                const bool eligible = driver == u"amdgpu" || (driver == u"i915" && source == IntelSource::Whole);
                QCOMPARE(p.canRecord(), eligible);
                auto s = sample(1);
                s.helperPath = u"/fake"_s;
                s.source = source;
                p.apply(s, 2000);
                p.stop(p.canRecord());
                s.time.boottime += std::chrono::milliseconds(1);
                p.apply(s, 2000);
                QCOMPARE(p.history(0).last().breakBefore, !eligible);
            }
        }
    }

    void states()
    {
        GpuStore store;
        GpuPage p(store);
        p.setLocale(QLocale::c());
        auto *combo = p.findChild<QComboBox *>();
        QCOMPARE(combo->accessibleName(), u"Graphics card"_s);
        for (int n : {0,1,2,5}) {
            cards(p, n);
            QCOMPARE(combo->count(), n);
            QCOMPARE(combo->isVisible(), n > 1);
            if (!n) {
                QVERIFY(std::ranges::any_of(p.findChildren<QLabel *>(), [](auto *l) {
                    return l->isVisible() && l->text() == u"No graphics cards found";
                }));
                continue;
            }
            QVERIFY(combo->itemData(n - 1, Qt::ToolTipRole).toString().contains(QString(300, 'W')));
            QVERIFY(!value(p, u"Name"_s)->toolTip().isEmpty());
        }
        for (auto driver : {u"nouveau"_s,u"nvidia"_s}) {
            cards(p, 1, driver);
            for (auto state : {S::Active,S::Asleep,S::Gone,S::Unavailable,S::Unsupported}) {
                p.apply(sample(0,state), 2000);
                QVERIFY(!plot(p,0)->isVisible());
                QCOMPARE(value(p,u"Driver"_s)->text(),driver);
                QCOMPARE(value(p,u"Status"_s)->isVisible(), state != S::Unsupported);
                QVERIFY(p.history(0).isEmpty());
            }
        }
        cards(p);
        for (auto state : {S::Gone,S::Unavailable}) {
            auto s = GpuSnapshot{};
            s.state = state;
            s.index = 0;
            s.failure.reason = GpuError::Denied;
            p.apply(s, 2000);
            QCOMPARE(value(p,u"Status"_s)->toolTip(),u"Access denied"_s);
            QCOMPARE(value(p,u"Usage"_s)->text(),u"—"_s);
        }
        auto s = sample(1);
        s.videoPercent.state = V::Failed;
        s.videoPercent.failure.reason = GpuError::Read;
        s.limitUw.state = V::Failed;
        p.apply(s, 2000);
        QCOMPARE(value(p,u"Video"_s)->text(),u"Unavailable"_s);
        QCOMPARE(value(p,u"Video"_s)->toolTip(),u"Couldn't read it"_s);
        QVERIFY(!value(p,u"Power"_s)->toolTip().contains(u" W"));
        s.videoPercent.state = V::Kept;
        s.state = S::Quiet;
        p.apply(s, 2000);
        QCOMPARE(value(p,u"Video"_s)->text(),u"0%"_s);
    }

    void placeholder()
    {
        GpuStore store;
        GpuPage p(store);
        cards(p, 1, u"nouveau"_s);
        p.apply(sample(1), 2000);
        QApplication::processEvents();
        auto *name = value(p, u"Name"_s);
        auto *status = value(p, u"Status"_s);
        QLabel *message = nullptr;
        for (auto *label : p.findChildren<QLabel *>())
            if (label->text().startsWith(u"Live readings"))
                message = label;
        QVERIFY(message && message->isVisible());
        const int center = (name->geometry().bottom() + status->geometry().top()) / 2;
        QVERIFY(qAbs(message->geometry().center().y() - center) <= 2);
    }

    void intelPage()
    {
        for (auto driver : {u"i915"_s, u"xe"_s}) {
            GpuStore store;
            GpuPage p(store);
            p.setLocale(QLocale::c());
            GpuInfo amd, intel;
            amd.driver = u"amdgpu"_s;
            intel.driver = driver;
            p.setCards({amd, intel});
            p.resize(516, 550);
            p.show();
            p.apply(sample(0), 500);
            auto *combo = p.findChild<QComboBox *>();
            combo->setCurrentIndex(1);
            QVERIFY(!plot(p,2)->isVisible());
            // i915 defaults to Whole card until discovery. Exercise Apps explicitly.
            QCOMPARE(plot(p,0)->accessibleName(), driver == u"i915" ? u"Usage"_s : u"App usage"_s);
            p.choose(IntelSource::Apps);
            p.applyChoice();
            QCOMPARE(plot(p,0)->accessibleName(), u"App usage"_s);
            auto s = Preview::sample(55, u"intel-asleep");
            s.index = 1;
            s.driver = driver;
            p.apply(s, 500);
            QApplication::processEvents();
            QVERIFY(plot(p,0)->isVisible());
            QVERIFY(plot(p,1)->isVisible());
            QCOMPARE(value(p,u"Usage"_s)->text(),u"0%"_s);
            QCOMPARE(value(p,u"Status"_s)->text(),u"Asleep"_s);
            QCOMPARE(value(p,u"UsageCaption"_s)->accessibleName(),u"App usage"_s);
            QCOMPARE(value(p,u"Usage"_s)->toolTip(),u"Added up from the apps Platinum Task Manager can read. The desktop itself isn't included."_s);
            QCOMPARE(value(p,u"Video"_s)->toolTip(),u"Average of the card's 2 video engines."_s);
            QCOMPARE(value(p,u"Shared"_s)->toolTip(),u"Approximate. Memory that apps share can count more than once."_s);
            for (auto field : {u"Memory"_s, u"Power"_s, u"Temperature"_s, u"Fan"_s, u"MemoryClock"_s})
                QVERIFY(!value(p,field)->isVisible());
            for (auto state : {S::Quiet, S::Active, S::Gone, S::Unavailable, S::Unsupported, S::Active}) {
                s = Preview::sample(60, u"intel");
                s.driver = driver;
                s.index = 1;
                s.state = state;
                if (state == S::Quiet)
                    s.usagePercent = s.videoPercent = {V::Kept, 0, {}, {}};
                if (state == S::Gone || state == S::Unavailable)
                    s.usagePercent = s.videoPercent = s.gpuHz = s.sharedUsed = {};
                p.apply(s, 500);
                QCOMPARE(plot(p,0)->isVisible(), state != S::Unsupported);
                QCOMPARE(value(p,u"Status"_s)->isVisible(),state == S::Gone || state == S::Unavailable);
                if (state == S::Quiet) {
                    QCOMPARE(value(p,u"Usage"_s)->text(), u"0%"_s);
                    QCOMPARE(p.history(1).size(), 1);
                }
                QVERIFY(!plot(p,2)->isVisible());
            }
            for (int size : {10, 14}) {
                auto font = p.font();
                font.setPointSize(size);
                p.setFont(font);
                p.resize(516, p.minimumSizeHint().height());
                QApplication::processEvents();
                QCOMPARE(p.width(), 516);
                const auto *clock = value(p,u"ClockCaption"_s);
                const auto *usage = value(p,u"Usage"_s);
                QCOMPARE(clock->x(), usage->x());
                QVERIFY(qAbs(clock->y() - usage->geometry().bottom()) <= 3);
                combo->setCurrentIndex(0);
                QApplication::processEvents();
                QVERIFY(clock->x() > usage->x());
                combo->setCurrentIndex(1);
                QApplication::processEvents();
                QCOMPARE(clock->x(), usage->x());
                for (auto field : {u"Usage"_s, u"Video"_s, u"Clock"_s, u"Shared"_s}) {
                    auto *label = value(p, field);
                    QVERIFY(label->isVisible());
                    QVERIFY(label->fontMetrics().horizontalAdvance(label->text()) <= label->width());
                }
            }
            auto *g = plot(p,0);
            const QPoint pos(g->width()-1,10);
            QHelpEvent e(QEvent::ToolTip,pos,g->mapToGlobal(pos));
            QApplication::sendEvent(g,&e);
            QVERIFY(QToolTip::text().contains(u"App usage:"));
            QVERIFY(!QToolTip::text().contains(u"Memory:"));
            s.usagePercent.state = V::Failed;
            s.usagePercent.failure.reason = GpuError::Denied;
            p.apply(s,500);
            QCOMPARE(value(p,u"Usage"_s)->text(),u"Unavailable"_s);
            QVERIFY(value(p,u"Usage"_s)->toolTip().contains(u"Access denied"));
            combo->setCurrentIndex(0);
            QCOMPARE(plot(p,0)->accessibleName(),u"Usage"_s);
            QCOMPARE(value(p,u"UsageCaption"_s)->accessibleName(),u"Usage"_s);
            QVERIFY(value(p,u"Usage"_s)->toolTip().isEmpty());
            QVERIFY(value(p,u"Video"_s)->toolTip().isEmpty());
            QVERIFY(value(p,u"Shared"_s)->toolTip().isEmpty());
            QVERIFY(plot(p,2)->isVisible());
        }
    }

    void wholePage()
    {
        using namespace std::chrono_literals;
        GpuStore store;
        GpuPage p(store);
        cards(p, 1, u"i915"_s);
        auto s = Preview::sample(0, u"intel-whole");
        p.apply(s, 1000);
        QCOMPARE(plot(p,0)->accessibleName(), u"Usage"_s);
        QCOMPARE(value(p,u"Usage"_s)->toolTip(), u"The whole card, read by KDE's helper. Compute work isn't included."_s);
        QVERIFY(value(p,u"Shared"_s)->toolTip().endsWith(u"Updates every 10 seconds."));
        s.time.boottime += 1s;
        s.state = S::Quiet;
        s.gpuHz.value = 550000000;
        p.apply(s, 1000);
        QCOMPARE(value(p,u"Clock"_s)->text(), u"550 MHz"_s);
        QCOMPARE(p.history(0).size(), 1);
        s.time.boottime += 1050ms;
        s.state = S::Active;
        p.apply(s, 1000);
        QCOMPARE(p.history(0).size(), 2);
        QVERIFY(!p.history(0).last().breakBefore);
        auto hover = [&](QStringView caption) {
            QApplication::processEvents();
            auto *g = plot(p,0);
            const QPoint pos(g->width()-1,10);
            QHelpEvent e(QEvent::ToolTip,pos,g->mapToGlobal(pos));
            QApplication::sendEvent(g,&e);
            QVERIFY(QToolTip::text().contains(caption));
        };
        hover(u"Usage:");
        p.choose(IntelSource::Apps, true);
        p.applyChoice();
        QVERIFY(p.history(0).isEmpty());
        s.source = IntelSource::Apps;
        p.apply(s, 1000);
        QVERIFY(value(p,u"Usage"_s)->toolTip().endsWith(u"KDE's helper stopped working. You can pick Whole card again in the Settings menu."));
        hover(u"App usage:");
        p.choose(IntelSource::Apps);
        s.helperPath.clear();
        p.apply(s, 1000);
        QVERIFY(value(p,u"Usage"_s)->toolTip().endsWith(u"KDE's helper isn't installed, so the whole card can't be shown."));
        hover(u"App usage:");
    }

    void pausedFailureTooltip_data()
    {
        QTest::addColumn<bool>("cancelRetry");
        QTest::addColumn<bool>("changeLanguage");
        QTest::newRow("revisit") << false << false;
        QTest::newRow("cancel-and-revisit") << true << false;
        QTest::newRow("language-change") << false << true;
        QTest::newRow("cancel-and-change-language") << true << true;
    }

    void pausedFailureTooltip()
    {
        QFETCH(bool, cancelRetry);
        QFETCH(bool, changeLanguage);
        constexpr auto failure = u"KDE's helper stopped working. You can pick Whole card again in the Settings menu.";
        constexpr auto translatedFailure = u"Der KDE-Helfer ist ausgefallen.";
        GpuStore store;
        GpuPage page(store);
        cards(page, 2, u"i915"_s);
        page.choose(IntelSource::Apps, true);
        page.applyChoice();
        auto sample = Preview::sample(0, u"intel");
        page.apply(sample, 2000);
        auto *usage = value(page, u"Usage"_s);
        const auto frozenReading = usage->text();
        QCOMPARE(page.history(0).size(), 1);
        QVERIFY(usage->toolTip().endsWith(failure));

        page.stop();
        page.choose(IntelSource::Whole);
        QVERIFY(!page.choice().failed);
        QVERIFY(usage->toolTip().endsWith(failure));
        if (cancelRetry) {
            page.choose(IntelSource::Apps);
            QVERIFY(usage->toolTip().endsWith(failure));
        }

        struct Translation : QTranslator {
            QString translate(const char *, const char *key, const char *, int) const override
            {
                if (QByteArrayView(key).startsWith("KDE's helper stopped working."))
                    return u"Der KDE-Helfer ist ausgefallen."_s;
                return {};
            }
            bool isEmpty() const override { return false; }
        } translation;
        if (changeLanguage) {
            QVERIFY(qApp->installTranslator(&translation));
            QEvent event(QEvent::LanguageChange);
            QApplication::sendEvent(&page, &event);
        }
        const auto expected = changeLanguage ? translatedFailure : failure;
        QVERIFY(usage->toolTip().endsWith(expected));
        auto *switcher = page.findChild<QComboBox *>();
        switcher->setCurrentIndex(1);
        QVERIFY(!usage->toolTip().endsWith(expected));
        switcher->setCurrentIndex(0);
        QVERIFY(usage->toolTip().endsWith(expected));
        QCOMPARE(usage->text(), frozenReading);
        QCOMPARE(page.history(0).size(), 1);

        page.applyChoice();
        if (cancelRetry) {
            // A new Apps-only sample replaces the frozen failure display.
            QVERIFY(usage->toolTip().endsWith(expected));
            page.apply(sample, 2000);
        }
        QVERIFY(!usage->toolTip().endsWith(expected));
    }

    void intelSpacing()
    {
        using namespace std::chrono;
        GpuStore store;
        GpuPage p(store);
        cards(p, 1, u"i915"_s);
        auto s = Preview::sample(0,u"intel");
        auto push = [&](int ms, S state) {
            s.state = state;
            s.time.boottime = milliseconds(ms);
            p.apply(s,500);
        };
        const auto &h = p.history(0);
        push(0,S::Active);
        push(500,S::Quiet);
        push(1800,S::Quiet);
        push(2000,S::Active);
        push(2500,S::Asleep);
        push(3000,S::Quiet);
        push(4000,S::Active);
        push(5500,S::Quiet);
        QCOMPARE(h.size(), 4);
        for (int i = 1; i < h.size(); ++i) {
            QCOMPARE(h[i].cadenceMs,2000);
            QVERIFY(!h[i].breakBefore);
        }
        for (int t = 0; t <= 5500; t += 100)
            QCOMPARE(bool(gpuPointAt(h, 5500, t)), t <= 5200);
        s.spacingMs = 6300;
        push(10300,S::Active);
        QCOMPARE(h.last().cadenceMs,6300);
        QVERIFY(!h.last().breakBefore);
        s.videoPercent = s.usagePercent = {};
        push(12000,S::Active);
        QCOMPARE(h.size(),5);
    }

    void temperatureDescriptions()
    {
        GpuStore store;
        GpuPage p(store);
        cards(p);
        auto s = sample(1);
        using State = CpuTemperatureState;
        for (auto severity : {State::High, State::Critical, State::Normal}) {
            s.edge.severity = s.junction.severity = s.memory.severity = severity;
            p.apply(s, 2000);
            const auto expected = severity == State::Normal ? QString()
                : severity == State::High ? u"High"_s : u"Critical"_s;
            for (auto field : {u"Temperature"_s, u"Hotspot"_s, u"MemoryTemp"_s})
                QCOMPARE(value(p, field)->accessibleDescription(), expected);
        }
    }

    void memoryAndRows()
    {
        GpuStore store;
        GpuPage p(store);
        p.setLocale(QLocale::c());
        for (bool absent : {false,true}) {
            cards(p);
            GpuSnapshot sleep;
            sleep.index = 0;
            sleep.state = S::Asleep;
            sleep.usagePercent.state = V::Fresh;
            p.apply(sleep, 2000);
            QVERIFY(plot(p,1)->isVisible());
            QCOMPARE(value(p,u"Video"_s)->text(),u"—"_s);
            QCOMPARE(value(p,u"Usage"_s)->text(),u"0%"_s);
            auto s = sample(1);
            s.dedicatedUsed.value = 926ULL << 20;
            if (absent)
                s.videoPercent.state = s.fanRpm.state = V::Absent;
            p.apply(s, 2000);
            QApplication::processEvents();
            QCOMPARE(value(p,u"Memory"_s)->text(),u"0.9 of 15.9 GB"_s);
            QCOMPARE(value(p,u"Memory"_s)->toolTip(),u"926.0 MB"_s);
            QCOMPARE(plot(p,0)->width(), absent ? plot(p,2)->width() : plot(p,1)->width());
            sleep.time.boottime = std::chrono::seconds(4);
            p.apply(sleep, 2000);
            QCOMPARE(plot(p,1)->isVisible(),!absent);
            QCOMPARE(value(p,u"Fan"_s)->isVisible(),!absent);
            QCOMPARE(value(p,u"Memory"_s)->text(),u"—"_s);
            QVERIFY(!p.history(0).last().values[2]);
            QVERIFY(std::ranges::any_of(p.findChildren<QLabel *>(), [](auto *l) {
                return l->isVisible() && l->text() == u"15.9 GB";
            }));
            s.time.boottime = std::chrono::seconds(6);
            p.apply(s, 2000);
            QCOMPARE(plot(p,1)->isVisible(),!absent);
            ++s.generation;
            s.videoPercent.state = V::NoReading;
            s.dedicatedTotal.state = V::Absent;
            p.apply(s, 2000);
            QVERIFY(!plot(p,2)->isVisible());
            QVERIFY(plot(p,1)->isVisible());
            QCOMPARE(value(p,u"Memory"_s)->text(),u"926.0 MB"_s);
        }
    }

    void formatting()
    {
        GpuStore store;
        GpuPage p(store);
        cards(p,2);
        p.setLocale(QLocale(QLocale::English, QLocale::UnitedStates));
        auto s = sample(1);
        s.dedicatedUsed.value = 400ULL << 20;
        s.dedicatedTotal.value = 512ULL << 20;
        s.defaultLimit = true;
        s.junction.severity = CpuTemperatureState::High;
        s.memory.severity = CpuTemperatureState::Critical;
        p.apply(s, 2000);
        QCOMPARE(value(p,u"Memory"_s)->text(),u"400.0 of 512.0 MB"_s);
        QCOMPARE(value(p,u"Fan"_s)->text(),u"1,193 RPM"_s);
        QVERIFY(value(p,u"Power"_s)->toolTip().contains(u"Default limit 304 W"));
        QVERIFY(value(p,u"Temperature"_s)->toolTip().contains(u"this card"));
        for (auto color : {Qt::white,Qt::black}) {
            auto pal = p.palette();
            pal.setColor(QPalette::Window,color);
            pal.setColor(QPalette::WindowText,color == Qt::white ? Qt::black : Qt::white);
            p.setPalette(pal);
            QVERIFY(value(p,u"Hotspot"_s)->palette().windowText() != pal.windowText());
            QVERIFY(value(p,u"MemoryTemp"_s)->palette().windowText() != value(p,u"Hotspot"_s)->palette().windowText());
        }
        p.setLocale(QLocale(QLocale::German));
        p.setFont(QFont(u"Noto Sans"_s,14));
        struct Translation : QTranslator {
            QString translate(const char *, const char *key, const char *, int) const override
            {
                if (QByteArrayView(key) == "Unavailable")
                    return u"Nicht verfügbar"_s;
                return QByteArrayView(key) == "Memory temperature" ? u"Grafikspeichertemperatur"_s : QString();
            }
            bool isEmpty() const override { return false; }
        } translation;
        QVERIFY(qApp->installTranslator(&translation));
        QEvent change(QEvent::LanguageChange);
        QApplication::sendEvent(&p,&change);
        QApplication::processEvents();
        QCOMPARE(value(p,u"Memory"_s)->text(),u"400,0 of 512,0 MB"_s);
        auto *caption = value(p,u"MemoryTempCaption"_s);
        QCOMPARE(caption->accessibleName(),u"Grafikspeichertemperatur"_s);
        QVERIFY(caption->toolTip().contains(caption->accessibleName()));
        QCOMPARE(p.width(),516);
        for (auto field : {u"Memory"_s,u"Clock"_s,u"Fan"_s,u"MemoryClock"_s}) {
            auto *l = value(p,field);
            QVERIFY2(l->heightForWidth(l->width()) <= l->height(), qPrintable(field));
        }
        QCOMPARE(p.history(0).size(),1);
        QVERIFY(value(p,u"Memory"_s)->wordWrap());
        s.fanRpm.state = V::Failed;
        s.fanRpm.failure.reason = GpuError::Denied;
        p.apply(s, 2000);
        auto *fan = value(p,u"Fan"_s);
        QVERIFY(fan->text().endsWith(u'…'));
        QVERIFY(fan->toolTip().contains(u"Nicht verfügbar"));
        QVERIFY(fan->toolTip().contains(u"Access denied"));
        p.resize(1200, p.height());
        QTRY_COMPARE(fan->text(), u"Nicht verfügbar"_s);
        QCOMPARE(fan->toolTip(), u"Access denied"_s);
        QCOMPARE(sizeUnit({(1ULL << 30) - 52428}), 1ULL << 30);
        QCOMPARE(sizeUnit({(1ULL << 30) - 52429}), 1ULL << 20);
    }

    void timeline()
    {
        GpuStore store;
        GpuPage p(store);
        cards(p,2);
        const auto &h = p.history(0);
        p.apply(sample(1), 2000);
        for (int i = 2; i < 5; ++i)
            p.apply(sample(i,S::Quiet), 2000);
        QCOMPARE(h.size(),1);
        p.apply(sample(5), 2000);
        QVERIFY(!h.last().breakBefore);
        for (int ms = 2000; ms <= 10000; ms += 100) {
            const auto *point = gpuPointAt(h,10000,ms);
            QVERIFY(point);
            QCOMPARE(point->timeMs,ms < 6000 ? 2000 : 10000);
        }
        auto s = sample(6);
        s.videoPercent.state = V::Failed;
        p.apply(s, 2000);
        QVERIFY(h.last().breaks[1] && !h.last().breaks[0] && !h.last().breakBefore);
        p.apply(sample(9), 2000);
        QVERIFY(h.last().breakBefore);
        QVERIFY(!gpuPointAt(h,18000,15000));
        int t = 10;
        for (auto state : {S::Gone,S::Unavailable,S::Unsupported}) {
            const int before = h.size();
            p.apply(sample(t++,state), 2000);
            QCOMPARE(h.size(),before);
            p.apply(sample(t++), 2000);
            QVERIFY(h.last().breakBefore);
        }
        s = sample(t++);
        s.crossedSuspend = true;
        p.apply(s, 2000);
        QVERIFY(h.last().breakBefore);
        p.stop();
        p.apply(sample(t++), 2000);
        QVERIFY(h.last().breakBefore);
        s = sample(t++);
        ++s.generation;
        p.apply(s, 2000);
        QCOMPARE(h.size(),1);
    }

    void intervalChanges()
    {
        GpuStore store;
        GpuPage p(store);
        cards(p);
        auto push = [&](int ms, int cadence, S state = S::Active) {
            auto s = sample(0, state);
            s.time.boottime = std::chrono::milliseconds(ms);
            p.apply(s, cadence);
        };
        const auto &h = p.history(0);
        int now = 0;
        for (int cadence : {500, 1000, 2000, 5000}) {
            const int start = now += cadence;
            push(now, cadence);
            do {
                now += cadence;
                push(now, cadence, now - start < 6300 ? S::Quiet : S::Active);
            } while (now - start < 6300);
            QVERIFY(!h.last().breakBefore);
            for (int t = start; t <= now; t += 100) {
                const auto *point = gpuPointAt(h, now, t);
                QVERIFY(point);
                QCOMPARE(point->timeMs, t - start < now - t ? start : now);
                QCOMPARE(point->cadenceMs, cadence);
                QCOMPARE(historyPointAge(now, *point, QLocale::c()).contains(u'.'), cadence == 500);
            }
        }

        for (bool quiet : {false, true}) {
            push(now += 5000, 5000);
            push(now += 4900, 500, quiet ? S::Quiet : S::Active);
            push(now += 1125, 500);
            QVERIFY(!h.last().breakBefore);
            push(now += 5000, 5000);
            push(now += 4900, 500, quiet ? S::Quiet : S::Active);
            push(now += 1126, 500);
            QVERIFY(h.last().breakBefore);
        }
    }

    void graphFill_data()
    {
        QTest::addColumn<QString>("driver");
        QTest::addColumn<int>("series");
        QTest::newRow("amd-usage") << u"amdgpu"_s << 0;
        QTest::newRow("amd-video") << u"amdgpu"_s << 1;
        QTest::newRow("amd-memory") << u"amdgpu"_s << 2;
        QTest::newRow("i915-usage") << u"i915"_s << 0;
        QTest::newRow("i915-video") << u"i915"_s << 1;
        QTest::newRow("xe-usage") << u"xe"_s << 0;
        QTest::newRow("xe-video") << u"xe"_s << 1;
    }

    void graphFill()
    {
        QFETCH(QString, driver);
        QFETCH(int, series);
        GpuStore store;
        GpuPage p(store);
        cards(p, 1, driver);
        const bool amd = driver == u"amdgpu";
        // Skip two ticks for a timeline gap, then fail just the tested series.
        for (const int seconds : {60, 65, 70, 85, 90, 95, 100, 105, 110, 115, 120, 125}) {
            auto s = Preview::sample(0, amd ? u"gaming" : u"intel");
            s.driver = driver;
            s.time.boottime = std::chrono::seconds(seconds);
            s.usagePercent.value = s.videoPercent.value = 80;
            s.dedicatedUsed.value = s.dedicatedTotal.value * 4 / 5;
            const std::array values{&s.usagePercent, &s.videoPercent, &s.dedicatedUsed};
            if (seconds == 100 || seconds == 115 || seconds == 125)
                values[series]->state = V::Failed;
            p.apply(s, 5000);
        }
        QApplication::processEvents();

        auto *graph = plot(p, series);
        QVERIFY(graph->isVisible());
        const QColor background(Qt::white);
        const QColor accent(20, 100, 220);
        auto palette = graph->palette();
        palette.setColor(QPalette::Window, background);
        palette.setColor(QPalette::Highlight, accent);
        graph->setPalette(palette);
        graph->setAutoFillBackground(true);
        const QImage image = graph->grab().toImage();
        const auto dpr = image.devicePixelRatio();
        const auto x = [&](double seconds) {
            return qRound(qRound((1 - (125 - seconds) / 120) * (graph->width() - 1)) * dpr);
        };
        const int belowLine = qRound((graph->height() - 1) * .62 * dpr);
        const int aboveLine = qRound((graph->height() - 1) * .12 * dpr);
        const QPoint single(x(120), qRound((graph->height() - 1) * .2 * dpr));
        constexpr std::array offsets{-1, 0, 1};
        QVERIFY(std::ranges::any_of(offsets, [&](int dx) {
            return std::ranges::any_of(offsets, [&](int dy) {
                return image.pixelColor(single + QPoint(dx, dy)) == accent;
            });
        }));
        for (double seconds : {77.5, 100., 115., 120.})
            QCOMPARE(image.pixelColor(x(seconds), belowLine), background);
        QCOMPARE(image.pixelColor(x(65), aboveLine), background);

        QImage reference(1, 1, QImage::Format_RGB32);
        reference.fill(background);
        auto fill = accent;
        fill.setAlpha(55);
        QPainter painter(&reference);
        painter.fillRect(reference.rect(), fill);
        painter.end();
        for (double seconds : {65., 90., 107.5})
            QCOMPARE(image.pixelColor(x(seconds), belowLine), reference.pixelColor(0, 0));
    }

    void linkedHover()
    {
        GpuStore store;
        GpuPage p(store);
        cards(p,2);
        for (int i = 0; i <= 240; ++i)
            p.apply(Preview::sample(i),500);
        QCOMPARE(p.history(0).size(),241);
        auto *g = plot(p,2);
        auto hover = [&](int x) {
            const QPoint pos(x,10);
            QHelpEvent e(QEvent::ToolTip,pos,g->mapToGlobal(pos));
            QApplication::sendEvent(g,&e);
        };
        auto marked = [&] {
            const auto color = p.palette().color(QPalette::Text);
            for (int i : {0,1,2}) {
                auto *w = plot(p,i);
                auto image = w->grab().toImage();
                if (image.pixelColor(image.width()-1,10) != color &&
                    image.pixelColor(image.width()-2,10) != color)
                    return false;
            }
            return true;
        };
        p.setLocale(QLocale::c());
        hover(0);
        QVERIFY(QToolTip::text().contains(u"119.8"));
        hover(g->width()-1);
        QVERIFY(marked());
        auto s = Preview::sample(241);
        s.videoPercent.state = V::Failed;
        p.apply(s,500);
        QVERIFY(QToolTip::text().contains(u"Video engine: —"));
        auto *combo = p.findChild<QComboBox *>();
        QToolTip::showText(combo->mapToGlobal(QPoint(1,1)),u"Other owner"_s,combo);
        QTRY_VERIFY_WITH_TIMEOUT(!marked(),500);
        QVERIFY(QToolTip::isVisible());
        hover(g->width()-1);
        QVERIFY(marked());
        QTRY_VERIFY_WITH_TIMEOUT(!QToolTip::isVisible(), 16000);
        QVERIFY(!marked());
        for (int i : {0,1,2,3,4}) {
            hover(g->width()-1);
            QVERIFY(marked());
            QWidget *tip = nullptr;
            for (auto *w : QApplication::topLevelWidgets())
                if (w->isVisible() && w->windowType() == Qt::ToolTip)
                    tip = w;
            QVERIFY(tip);
            if (i == 0)
                tip->hide();
            else if (i == 1)
                delete tip;
            else if (i == 2)
                QTest::mousePress(g,Qt::LeftButton);
            else if (i == 3) {
                QEvent leave(QEvent::Leave);
                QApplication::sendEvent(g,&leave);
            } else
                combo->setCurrentIndex(1);
            QVERIFY(!marked());
        }
        combo->setCurrentIndex(0);
        s = Preview::sample(242);
        s.videoPercent.state = V::Absent;
        p.apply(s,500);
        hover(g->width()-1);
        QVERIFY(!QToolTip::text().contains(u"Video engine"));
    }
};
QTEST_MAIN(GpuPageTest)
#include "gpupage-test.moc"
