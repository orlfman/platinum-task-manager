// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procpage.h"

#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QTranslator>
#include <QtTest>

using namespace About;
using namespace Qt::StringLiterals;

namespace
{
constexpr ProcessMemory pss(quint64 kib) { return {ProcessMemorySource::Pss, ProcessMemoryReason::None, kib}; }
constexpr ProcessMemory rss(quint64 kib) { return {ProcessMemorySource::Rss, ProcessMemoryReason::AccessDenied, kib}; }

QList<ProcessRow> rows()
{
    return {{{22, 40}, u"Alpha"_s, u"/fixture/alpha"_s, 'R', 11, 4.0, rss(126362), {}, {}, {}},
            {{11, 60}, u"alpha"_s, {}, 'Z', 1, {}, {ProcessMemorySource::Hidden, ProcessMemoryReason::NoAddressSpace, 0},
                 u"studio"_s, u"Studio"_s, {}},
            {{33, 50}, u"Beta"_s, u"/fixture/beta"_s, 'S', 4, 6.0, pss(10), u"editor"_s, u"Editor"_s, {}},
            {{44, 70}, u"Gamma"_s, {}, 'D', 4, 1.0, pss(2097152), {}, {}, {}}};
}

struct View {
    ProcessPage page;
    QTableView *table = page.findChild<QTableView *>();
    QLineEdit *filter = page.findChild<QLineEdit *>();
    QSortFilterProxyModel *proxy = qobject_cast<QSortFilterProxyModel *>(table->model());

    QList<uint> pids() const
    {
        QList<uint> pids;
        for (int row = 0; row < proxy->rowCount(); ++row)
            pids.append(proxy->index(row, 1).data().toString().toUInt());
        return pids;
    }
};
}

class ProcessPageTest final : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void sorting()
    {
        View view;
        view.page.applySample(rows());
        const QStringList titles{u"Name"_s, u"PID"_s, u"Status"_s, u"CPU"_s, u"Memory"_s, u"Threads"_s, u"Application"_s};
        QCOMPARE(view.proxy->columnCount(), titles.size());
        const QList<QList<uint>> ascending{{11, 22, 33, 44}, {11, 22, 33, 44}, {22, 33, 44, 11},
            {44, 22, 33, 11}, {33, 22, 44, 11}, {11, 33, 44, 22}, {33, 11, 22, 44}};
        const QList<QList<uint>> descending{{44, 33, 11, 22}, {44, 33, 22, 11}, {11, 44, 33, 22},
            {33, 22, 44, 11}, {44, 22, 33, 11}, {22, 33, 44, 11}, {11, 33, 22, 44}};
        QCOMPARE(view.pids(), ascending[0]);
        for (int col = 0; col < titles.size(); ++col) {
            QCOMPARE(view.proxy->headerData(col, Qt::Horizontal).toString(), titles[col]);
            view.table->sortByColumn(col, Qt::AscendingOrder);
            QCOMPARE(view.pids(), ascending[col]);
            view.table->sortByColumn(col, Qt::DescendingOrder);
            QCOMPARE(view.pids(), descending[col]);
        }
    }

    void values()
    {
        View view;
        view.page.setLocale(QLocale::c());
        auto sample = rows();
        for (const auto reason : {ProcessMemoryReason::AccessDenied, ProcessMemoryReason::AwaitingSweep,
                                  ProcessMemoryReason::RollupUnavailable, ProcessMemoryReason::ReadFailed}) {
            const auto pid = uint(sample.size() + 100);
            ProcessRow row;
            row.identity = {pid, pid};
            row.memory.reason = reason;
            sample.append(row);
        }
        view.page.applySample(sample);
        view.table->sortByColumn(1, Qt::AscendingOrder);
        const auto data = [&](int row, int column, int role = Qt::DisplayRole) {
            return view.proxy->index(row, column).data(role).toString();
        };
        QCOMPARE(data(0, 0, Qt::ToolTipRole), u"Unavailable"_s);
        QCOMPARE(data(1, 0, Qt::ToolTipRole), u"/fixture/alpha"_s);
        QCOMPARE(data(1, 4), u"≈ 123.4 MB"_s);
        QCOMPARE(data(1, 4, Qt::AccessibleTextRole), u"approximately 123.4 MB"_s);
        QVERIFY(data(1, 4, Qt::ToolTipRole).contains(u"shared memory is counted in full"));
        QCOMPARE(data(2, 4), u"< 0.1 MB"_s);
        QCOMPARE(data(3, 4), u"2.0 GB"_s);
        QCOMPARE(data(0, 4), u"—"_s);
        const QStringList hidden{u"address space"_s, u"locked"_s, u"not been measured"_s,
                                 u"kernel"_s, u"could not be read"_s};
        for (int i = 0; i < hidden.size(); ++i)
            QVERIFY(data(i == 0 ? 0 : i + 3, 4, Qt::ToolTipRole).contains(hidden[i]));
        view.page.clearCpu();
        for (int row = 0; row < view.proxy->rowCount(); ++row)
            QCOMPARE(data(row, 3), u"—"_s);
    }

    void selectionAndDiff()
    {
        View view;
        auto sample = rows();
        view.page.show();
        view.page.applySample(sample);
        auto *source = view.proxy->sourceModel();
        QSignalSpy resets(source, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(source, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(source, &QAbstractItemModel::rowsRemoved);
        QSignalSpy changed(source, &QAbstractItemModel::dataChanged);
        view.table->selectRow(1);
        const auto selected = [&] {
            const auto rows = view.table->selectionModel()->selectedRows(1);
            return rows.isEmpty() ? 0u : rows.first().data().toString().toUInt();
        };
        QCOMPARE(selected(), 22u);
        view.table->sortByColumn(4, Qt::DescendingOrder);
        QCOMPARE(selected(), 22u);
        view.filter->setText(u"beTa"_s);
        QCOMPARE(view.pids(), QList<uint>{33});
        QCOMPARE(selected(), 0u);
        view.filter->setText(u"2"_s);
        QCOMPARE(view.pids(), QList<uint>{});
        QVERIFY(view.page.findChild<QLabel *>(u"processEmpty"_s)->isVisible());
        view.filter->setText(u"22"_s);
        QCOMPARE(view.pids(), QList<uint>{22});
        QCOMPARE(selected(), 22u);
        QCOMPARE(changed.size(), 0);
        view.filter->clear();
        sample.removeAt(2);
        sample[0].threads = 15;
        sample.append({{88, 19}, u"New"_s, {}, 'I', 2, {}, pss(10), {}, {}, {}});
        view.page.applySample(sample);
        QCOMPARE(resets.size(), 0);
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(removed.size(), 1);
        QVERIFY(changed.size() >= 1);
        QCOMPARE(selected(), 22u);
        view.filter->setText(u"none"_s);
        ++sample[0].identity.startTime;
        view.page.applySample(sample);
        view.filter->clear();
        QCOMPARE(selected(), 0u);
    }

    void localeAndWidth_data()
    {
        QTest::addColumn<QString>("locale");
        QTest::addColumn<QString>("heading");
        QTest::addColumn<QString>("state");
        QTest::newRow("German") << u"de_DE"_s << u"Anwendungsprogrammzuordnung"_s << u"Wartet auf Datenträger"_s;
        QTest::newRow("Russian") << u"ru_RU"_s << u"Принадлежность к установленному приложению"_s << u"Ожидание дисковой операции"_s;
    }

    void localeAndWidth()
    {
        QFETCH(QString, locale);
        QFETCH(QString, heading);
        QFETCH(QString, state);
        class Translation final : public QTranslator {
        public:
            QString heading, state;
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                const QByteArrayView name(context), label(source);
                if (name == "ProcessStatus" && label == "Waiting (disk)")
                    return state;
                if (name.endsWith("ProcessPage") && (label == "Application" || label == "Threads"))
                    return heading;
                return {};
            }
        } translation;
        translation.heading = heading;
        translation.state = state;
        View view;
        auto sample = rows();
        sample[3].appName = heading;
        view.page.resize(548, 350);
        view.page.show();
        view.page.applySample(sample);
        view.page.setLocale(QLocale(locale));
        QCoreApplication::installTranslator(&translation);
        QEvent language(QEvent::LanguageChange);
        QCoreApplication::sendEvent(&view.page, &language);
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&translation); });
        for (int col = 0; col < 7; ++col) {
            view.table->sortByColumn(col, Qt::DescendingOrder);
            QCoreApplication::processEvents();
            QCOMPARE(view.table->horizontalHeader()->length(), view.table->viewport()->width());
            QCOMPARE(view.table->horizontalHeader()->sortIndicatorSection(), col);
            QCOMPARE(view.table->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
            QCOMPARE(view.page.width(), 548);
        }
        view.table->sortByColumn(1, Qt::AscendingOrder);
        QCOMPARE(view.proxy->headerData(6, Qt::Horizontal).toString(), heading);
        QCOMPARE(view.proxy->index(3, 2).data().toString(), state);
        QVERIFY(view.proxy->index(1, 4).data().toString().contains(u"123,4"));
        if (qEnvironmentVariable("QT_SCALE_FACTOR") == u"1.5"_s)
            QCOMPARE(view.page.devicePixelRatioF(), 1.5);
    }
};

QTEST_MAIN(ProcessPageTest)
#include "procpage-test.moc"
