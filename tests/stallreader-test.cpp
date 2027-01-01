// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "data/detached_p.h"
#include "data/progress_p.h"
#include "data/stallreader_p.h"

#include <QSemaphore>
#include <QTest>

#include <future>

using namespace About;
using namespace std::chrono_literals;

namespace
{
constexpr auto Prompt = 5s; // Real time. Everything here is done long before.

// A reader and a clock that only the test moves. Each request goes on by one bit
// of progress whenever the test lets it.
struct Trial {
    using Task = StallReader::Task;

    StallReader reader{"ptm-test"};
    QSemaphore entered, go, made;
    std::stop_source page, caller;
    std::atomic_int parts = 0; // Of checks, begun.

    ~Trial()
    {
        reader.close();
        go.release(1000);
        QVERIFY(Detached::finished(Prompt)); // It uses all of this.
    }

    void move(std::chrono::milliseconds by)
    {
        Limits::ahead += std::chrono::nanoseconds(by).count();
        reader.clockMoved();
    }
    StallReader::Wait wait(bool ofPage = false, std::chrono::milliseconds until = 10s)
    {
        StallReader::Wait wait{Limits::now() + until, caller.get_token()};
        if (ofPage)
            wait.page = page.get_token();
        return wait;
    }
    // One that takes so many steps.
    StallReader::Work work(int steps)
    {
        return [this, steps](const Task &task) {
            entered.release();
            for (int i = 0; i < steps && !task.stop.stop_requested(); ++i) {
                go.acquire();
                Progress::made();
                made.release();
            }
        };
    }
    StallReader::Work part(int steps)
    {
        return [this, inner = work(steps)](const Task &task) { ++parts; inner(task); };
    }
    std::future<bool> ask(StallReader::Work work, StallReader::Check check = {}, std::chrono::milliseconds until = 10s)
    {
        return std::async(std::launch::async, [=, this] { return reader.run(wait(false, until), work, check); });
    }
    // Lets it do one step that took this long.
    void step(std::chrono::milliseconds by)
    {
        move(by);
        go.release();
        QVERIFY(made.tryAcquire(1, Prompt));
    }
    // A request that has stalled in its only step, and has come back.
    void stall(StallReader::Check check)
    {
        auto answer = ask(work(1), std::move(check));
        QVERIFY(entered.tryAcquire(1, Prompt));
        const auto before = reader.stalls();
        move(2s);
        QCOMPARE(answer.wait_for(Prompt), std::future_status::ready);
        QVERIFY(!answer.get());
        QCOMPARE(reader.stalls(), before + 1);
        back();
    }
    // The waiting read returns. Until then no check can begin.
    void back()
    {
        const int before = parts;
        go.release();
        QVERIFY(made.tryAcquire(1, Prompt));
        QTest::qWait(20);
        QCOMPARE(parts.load(), before); // Nobody has asked yet.
        QVERIFY(!reader.available());
    }
    bool open() { return QTest::qWaitFor([&] { return reader.available(); }, Prompt); }
    // An update of a page. True: requests go through.
    bool update() { return reader.run(wait(true), [](const Task &) {}, {}); }
};
}

class StallReaderTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void answers()
    {
        Trial t;
        QCOMPARE(t.reader.ask<int>(t.wait(), [](const auto &) { return 7; }, {}), std::optional(7));
        QVERIFY(t.reader.available());
        QCOMPARE(t.reader.stalls(), 0u);
    }

    // Slow but moving isn't a stall until ten seconds.
    void moving()
    {
        Trial t;
        auto answer = t.ask(t.work(20), {}, 60s);
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        for (int i = 0; i < 6; ++i) {
            t.step(1600ms);
            QVERIFY(t.reader.available());
        }
        t.move(500ms); // 10.1 in all.
        QCOMPARE(answer.wait_for(Prompt), std::future_status::ready);
        QVERIFY(!answer.get());
        QVERIFY(!t.reader.available());
        QCOMPARE(t.reader.stalls(), 1u);
        t.go.release();
        QVERIFY(t.made.tryAcquire(1, Prompt));
        QCOMPARE(t.reader.stalls(), 1u); // Once.
    }

    // Nobody asks while it lasts, and it's over before anybody does (#712, #749).
    void unasked()
    {
        Trial t;
        auto answer = t.ask(t.work(1));
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        t.caller.request_stop();
        QCOMPARE(answer.wait_for(Prompt), std::future_status::ready);
        QVERIFY(!answer.get());
        Limits::ahead += std::chrono::nanoseconds(5s).count();
        t.go.release();
        QVERIFY(t.made.tryAcquire(1, Prompt));
        QCOMPARE(t.reader.stalls(), 1u);
        QVERIFY(!t.reader.available());
    }

    // One who only waited for the others gives up, and that is no stall (#696).
    void queue()
    {
        Trial t;
        auto first = t.ask(t.work(3), {}, 60s);
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        std::atomic_int late = 0;
        auto second = t.ask([&](const auto &) { ++late; }, {}, 3s);
        QTest::qWait(30);
        t.step(1500ms);
        t.step(1500ms);
        QCOMPARE(second.wait_for(Prompt), std::future_status::ready);
        QVERIFY(!second.get());
        QVERIFY(t.reader.available());
        QCOMPARE(t.reader.stalls(), 0u);
        t.step(1s);
        QVERIFY(first.get());
        QVERIFY(t.reader.run(t.wait(), [](const auto &) {}, {}));
        QCOMPARE(late.load(), 0); // It has left the queue.
    }

    // The read comes back at once, before the one in the queue has heard of the
    // stall. It isn't done as if nothing had happened (#761).
    void queueBehindStall()
    {
        for (int i = 0; i < 20; ++i) {
            Trial t;
            std::atomic_int ran = 0;
            auto first = t.ask(t.work(1), {t.part(0)});
            QVERIFY(t.entered.tryAcquire(1, Prompt));
            auto second = t.ask([&](const auto &) { ++ran; });
            QVERIFY(QTest::qWaitFor([&] { return t.reader.now().queued == 1; }));
            Limits::ahead += std::chrono::nanoseconds(3s).count(); // Nobody is woken.
            t.go.release();
            QCOMPARE(second.wait_for(Prompt), std::future_status::ready);
            QVERIFY(!first.get() && !second.get());
            QCOMPARE(ran.load(), 0);
            QVERIFY(!t.reader.available());
            QVERIFY(!t.update());
            QVERIFY(t.open());
            QCOMPARE(ran.load(), 0);
        }
    }

    void expiredInQueue_data()
    {
        QTest::addColumn<bool>("stopped");
        QTest::newRow("too late") << false;
        QTest::newRow("stopped") << true;
    }

    // It has waited too long, or was told to stop, before its turn comes. Then it
    // isn't begun, whether or not its caller knows that yet (#768).
    void expiredInQueue()
    {
        QFETCH(bool, stopped);
        for (int i = 0; i < 20; ++i) {
            Trial t;
            std::atomic_int ran = 0;
            std::stop_source caller;
            auto first = t.ask(t.work(6), {}, 60s);
            QVERIFY(t.entered.tryAcquire(1, Prompt));
            auto second = std::async(std::launch::async, [&] {
                return t.reader.run({Limits::now() + 5s, caller.get_token()}, [&](const auto &) { ++ran; }, {});
            });
            QVERIFY(QTest::qWaitFor([&] { return t.reader.now().queued == 1; }));
            for (int step = 0; step < 6; ++step) {
                if (!stopped)
                    Limits::ahead += std::chrono::nanoseconds(1s).count(); // Nobody is woken.
                else if (step == 5)
                    caller.request_stop();
                t.go.release();
                QVERIFY(t.made.tryAcquire(1, Prompt));
            }
            QCOMPARE(second.wait_for(Prompt), std::future_status::ready);
            QVERIFY(first.get() && !second.get());
            QCOMPARE(ran.load(), 0);
            QVERIFY(t.reader.available());
            QCOMPARE(t.reader.stalls(), 0u);
        }
    }

    // The caller doesn't wake up until there is an answer, which is too late (#762).
    void lateAnswer()
    {
        Trial t;
        auto answer = t.ask(t.work(6), {}, 5s);
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        for (int i = 0; i < 6; ++i) {
            Limits::ahead += std::chrono::nanoseconds(1s).count();
            t.go.release();
            QVERIFY(t.made.tryAcquire(1, Prompt));
        }
        QCOMPARE(answer.wait_for(Prompt), std::future_status::ready);
        QVERIFY(!answer.get());
        QCOMPARE(t.reader.stalls(), 0u);
        QVERIFY(t.reader.available());
    }

    void leftAndStuck_data()
    {
        QTest::addColumn<bool>("stallFirst");
        QTest::newRow("left first") << false;
        QTest::newRow("stalled first") << true;
    }

    // The page is left while the check waits. Only a stall from before that makes
    // the next page wait for 30 seconds (#763).
    void leftAndStuck()
    {
        QFETCH(bool, stallFirst);
        Trial t;
        t.stall({t.part(1)});
        QVERIFY(!t.update());
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        if (stallFirst)
            Limits::ahead += std::chrono::nanoseconds(3s).count();
        t.page.request_stop();
        t.move(3s);
        QVERIFY(!t.reader.available());
        QCOMPARE(t.reader.stalls(), stallFirst ? 2u : 1u);
        t.page = std::stop_source();
        QVERIFY(!t.update()); // It's still stuck.
        t.go.release();
        QVERIFY(t.made.tryAcquire(1, Prompt));
        QTest::qWait(20);
        const int before = t.parts;
        QVERIFY(!t.update());
        QTest::qWait(20);
        QCOMPARE(t.parts.load(), before + !stallFirst);
        if (stallFirst) {
            t.move(31s);
            QVERIFY(!t.update());
        }
        t.go.release();
        QVERIFY(t.open());
    }

    void recovery()
    {
        Trial t;
        t.stall({t.part(1), t.part(1)});
        // Neither an action nor a question about the state starts the check.
        QVERIFY(!t.reader.run(t.wait(), [](const auto &) {}, {}));
        QTest::qWait(20);
        QCOMPARE(t.parts.load(), 0);
        QVERIFY(!t.update()); // This does, but has no answer itself.
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        QVERIFY(!t.update());
        t.step(1900ms);
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        QVERIFY(!t.reader.available());
        t.step(1900ms);
        QVERIFY(t.open());
        QCOMPARE(t.parts.load(), 2);
        QVERIFY(t.update());
        QCOMPARE(t.reader.stalls(), 1u);
    }

    // Each part has the time of a request for itself (#754).
    void partsOfCheck_data()
    {
        QTest::addColumn<QList<int>>("seconds");
        QTest::addColumn<bool>("passes");
        QTest::newRow("three and eight") << QList<int>{3, 8} << true;
        QTest::newRow("six, six and six") << QList<int>{6, 6, 6} << true;
        QTest::newRow("eleven") << QList<int>{1, 11} << false;
    }
    void partsOfCheck()
    {
        QFETCH(QList<int>, seconds);
        QFETCH(bool, passes);
        Trial t;
        StallReader::Check check;
        for (int count : seconds)
            check.push_back(t.part(count));
        t.stall(check);
        for (int round = 0; round < (passes ? 1 : 3); ++round) {
            const auto stalls = t.reader.stalls();
            QVERIFY(!t.update());
            for (int count : seconds) {
                QVERIFY(t.entered.tryAcquire(1, Prompt));
                for (int i = 0; i < std::min(count, 10); ++i)
                    t.step(1s);
            }
            if (passes) {
                QVERIFY(t.open());
                continue;
            }
            QVERIFY(!t.reader.available());
            QCOMPARE(t.reader.stalls(), stalls + 1);
            QTest::qWait(50); // The pause begins when the thread has come back.
            t.move(29s); // However often, and not before a pause.
            const int parts = t.parts;
            QVERIFY(!t.update());
            QTest::qWait(20);
            QCOMPARE(t.parts.load(), parts);
            t.move(2s);
        }
    }

    // A drive that is only slow doesn't switch back and forth (#747).
    void pause()
    {
        Trial t;
        t.stall({t.part(0)});
        QVERIFY(!t.update());
        QVERIFY(t.open());
        t.entered.acquire(t.entered.available());
        t.move(20s);
        t.stall({t.part(0)}); // Again, within 30 seconds.
        QVERIFY(!t.update());
        QTest::qWait(20);
        QCOMPARE(t.parts.load(), 1);
        t.move(31s);
        QVERIFY(!t.update());
        QVERIFY(t.open());
        // Much later it's a new one.
        t.entered.acquire(t.entered.available());
        t.move(31s);
        t.stall({t.part(0)});
        QVERIFY(!t.update());
        QVERIFY(t.open());
    }

    // The check ends with its page, before the next read (#752).
    void pageLeft_data()
    {
        QTest::addColumn<bool>("begun");
        QTest::newRow("before") << false;
        QTest::newRow("in the middle") << true;
    }
    void pageLeft()
    {
        QFETCH(bool, begun);
        Trial t;
        std::atomic_bool abandoned = false;
        auto first = [&, inner = t.part(1)](const auto &task) {
            inner(task);
            abandoned = Progress::abandoned() && task.stop.stop_requested();
        };
        t.stall({first, t.part(1)});
        if (!begun) {
            t.page.request_stop();
            QVERIFY(!t.update());
            QTest::qWait(20);
            QCOMPARE(t.parts.load(), 0);
        } else {
            QVERIFY(!t.update());
            QVERIFY(t.entered.tryAcquire(1, Prompt));
            t.page.request_stop();
            t.step(1s);
            QTRY_VERIFY(abandoned.load());
            QTest::qWait(20);
            QCOMPARE(t.parts.load(), 1);
        }
        QVERIFY(!t.reader.available());
        // The next one starts anew, without a pause.
        t.page = std::stop_source();
        const int before = t.parts;
        QTRY_VERIFY((t.update(), t.parts.load() > before));
        t.go.release(2);
        QVERIFY(t.open());
        QCOMPARE(t.reader.stalls(), 1u);
    }

    void close_data()
    {
        QTest::addColumn<int>("state");
        QTest::newRow("reading") << 0;
        QTest::newRow("stalled") << 1;
        QTest::newRow("checking") << 2;
    }
    void close()
    {
        QFETCH(int, state);
        Trial t;
        if (state == 2) {
            t.stall({t.part(1)});
            QVERIFY(!t.update());
            QVERIFY(t.entered.tryAcquire(1, Prompt));
            t.reader.close();
        } else {
            auto answer = t.ask(t.work(1));
            QVERIFY(t.entered.tryAcquire(1, Prompt));
            auto behind = t.ask([](const auto &) {});
            if (state == 1)
                t.move(3s);
            t.reader.close();
            QCOMPARE(answer.wait_for(Prompt), std::future_status::ready);
            QCOMPARE(behind.wait_for(Prompt), std::future_status::ready);
            QVERIFY(!answer.get() && !behind.get());
        }
        QVERIFY(!t.reader.available());
        QVERIFY(!t.update());
    }

    // What belongs to the caller never runs after it has left.
    void whileWanted()
    {
        Trial t;
        std::atomic_int ran = 0, result = -1;
        auto answer = t.ask([&](const auto &task) {
            QVERIFY(task.whileWanted([&] { ++ran; }));
            t.entered.release();
            t.go.acquire();
            result = task.whileWanted([&] { ++ran; });
        });
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        t.caller.request_stop();
        QVERIFY(!answer.get());
        t.go.release();
        QTRY_COMPARE(result.load(), 0);
        QCOMPARE(ran.load(), 1);
    }

    // No new stall can be noted while the last question and what depends on it run.
    void hold()
    {
        Trial t;
        auto answer = t.ask(t.work(1));
        QVERIFY(t.entered.tryAcquire(1, Prompt));
        bool before = false;
        t.reader.hold([&](bool available, quint64) {
            before = available;
            Limits::ahead += std::chrono::nanoseconds(3s).count();
        });
        QVERIFY(before);
        t.reader.hold([&](bool available, quint64) { before = available; });
        QVERIFY(!before); // One that is due counts here already.
        QVERIFY(!answer.get());
    }
};

QTEST_GUILESS_MAIN(StallReaderTest)
#include "stallreader-test.moc"
