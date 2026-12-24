// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tools/disk-preset.h"
#include "tools/memory-preset.h"

#include <QFontDatabase>
#include <QAbstractItemView>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QScrollArea>
#include <QRandomGenerator>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>
#include <QTest>
#include <QToolTip>
#include <QTreeView>

#include <numeric>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
struct Preview {
    DiskStore store;
    DiskPage page{store};
    explicit Preview(int disks = 6)
    {
        page.setLocale(QLocale(QLocale::English, QLocale::UnitedStates));
        page.resize(584, 560);
        Mockup::DiskPreview::populate(page, store, disks);
    }
    template <class T = QLabel> T *find(const char *name) const { return page.findChild<T *>(QLatin1StringView(name)); }
    QString text(const char *name) const { return find(name)->accessibleName(); }
    DiskId id(int number) const { return store.inventory().disks[number - 1].id; }
    QTreeView *table() const { return find<QTreeView>("diskOverview"); }
    QString cell(int row, int column) const { return table()->model()->index(row, column).data().toString(); }
    QString tip(int row, int column) const { return table()->model()->index(row, column).data(Qt::ToolTipRole).toString(); }
};
}

class DiskPageTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rates_data();
    void rates();
    void ceilings();
    void percentages();
    void responses();
    void volumes();
    void temperatures();
    void heading();
    void firstChoice_data();
    void firstChoice();
    void nextExpiry();
    void lateDetails();
    void mountPrivacy();
    void shorterList();
    void switcher();
    void lastDisks();
    void readings();
    void unknownReadings();
    void totalsTips();
    void overviewCells();
    void overviewOpens_data();
    void overviewOpens();
    void overviewQuiet();
    void filesystems();
    void untrustedText();
    void namesFit();
    void headingsWithLargeFonts_data();
    void headingsWithLargeFonts();
    void nothingCutOff_data();
    void nothingCutOff();
    void fullestGrows();
    void columnDrag();
    void columnNarrowed_data();
    void columnNarrowed();
    void columnRegrown();
    void columnSteps();
    void columnLimits();
    void windowHeight();
    void rightToLeft();
    void detached();
};

void DiskPageTest::rates_data()
{
    QTest::addColumn<double>("rate");
    QTest::addColumn<QString>("text");
    QTest::newRow("0") << 0. << u"0 KB/s"_s;
    QTest::newRow("1023 B") << 1023. << u"0 KB/s"_s;
    QTest::newRow("1 KB") << 1024. << u"1.0 KB/s"_s;
    QTest::newRow("9.94 KB") << 9.94 * 1024 << u"9.9 KB/s"_s;
    QTest::newRow("9.96 KB") << 9.96 * 1024 << u"10 KB/s"_s;
    QTest::newRow("212 MB") << 212. * 1048576 << u"212 MB/s"_s;
    QTest::newRow("1.4 GB") << 1.4 * 1073741824 << u"1.4 GB/s"_s;
}

void DiskPageTest::rates()
{
    QFETCH(double, rate);
    QTEST(diskRateText(rate, QLocale(u"en_US"_s)), "text");
}

void DiskPageTest::ceilings()
{
    constexpr double K = 1024, M = K * 1024, G = M * 1024;
    const auto check = [](double peak, double expected) { QCOMPARE(diskRateCeiling(peak), expected); };
    check(0, 100 * K);
    check(100 * K - 1, 100 * K);
    check(100 * K, 200 * K);
    check(499 * K, 500 * K);
    check(500 * K, M);
    double last = M;
    for (const double step : {2., 5., 10., 20., 50., 100., 200., 500.}) {
        check(last, step * M);
        last = step * M;
    }
    check(500 * M, G);
    check(3 * G, 5 * G);
}

void DiskPageTest::percentages()
{
    const QLocale us(u"en_US"_s);
    QCOMPARE(diskPercentText(0, us), u"0%"_s);
    QCOMPARE(diskPercentText(.05, us), u"< 1%"_s);
    QCOMPARE(diskPercentText(1, us), u"1%"_s);
    QCOMPARE(diskPercentText(99.6, us), u"100%"_s);
}

void DiskPageTest::responses()
{
    const QLocale us(u"en_US"_s);
    QCOMPARE(diskResponseText({.4, 20}, us), u"0.4 ms"_s);
    QCOMPARE(diskResponseText({.05, 20}, us), u"< 0.1 ms"_s);
    QCOMPARE(diskResponseText({8 / 19., 19}, us), u"< 1 ms"_s);
    QCOMPARE(diskResponseText({12.4, 5}, us), u"12 ms"_s);
}

void DiskPageTest::volumes()
{
    DiskVolume volume;
    QVERIFY(!volume.percent()); // Not measured.
    volume.space = DiskSpace{1000, 1, 899};
    QCOMPARE(volume.percent(), 1); // Rounded up, as df.
    volume.space = DiskSpace{1000, 900, 0};
    QCOMPARE(volume.percent(), 100);
    volume.space->used = 0;
    QVERIFY(!volume.percent()); // Nothing to divide by.
    volume.space->used = volume.space->available = std::numeric_limits<quint64>::max();
    QCOMPARE(volume.percent(), 50);
    // Exactly n percent stays n percent.
    for (int n = 0; n <= 100; ++n) {
        volume.space = DiskSpace{409600, quint64(n) * 4096, quint64(100 - n) * 4096};
        QCOMPARE(volume.percent(), n);
        volume.space->used += n < 100;
        volume.space->available -= n < 100;
        QCOMPARE(volume.percent(), std::min(n + 1, 100));
    }
    DiskDetails details;
    QVERIFY(!details.fullest());
    auto other = Mockup::DiskPreview::volume(u"/a"_s, "ext4", 100, 16.2);
    auto more = Mockup::DiskPreview::volume(u"/b"_s, "ext4", 100, 16.8); // Both show 17%.
    details.volumes = {other, more};
    QCOMPARE(details.fullest()->name, u"/b"_s);
    details.volumes = {other, other};
    QCOMPARE(details.fullest(), &details.volumes->front());
    // A boot partition doesn't stand for the disk, however full it is.
    const auto on = [](const QString &path, double used) { return Mockup::DiskPreview::volume(path, "ext4", 100, used); };
    for (const auto &boot : {u"/boot"_s, u"/boot/efi"_s, u"/efi"_s}) {
        details.volumes = {on(u"/"_s, 6), on(boot, 90)};
        QCOMPARE(details.fullest()->name, u"/"_s);
        details.volumes = {on(boot, 90), on(u"/"_s, 6), on(u"/home"_s, 40)}; // Everything else as before.
        QCOMPARE(details.fullest()->name, u"/home"_s);
        details.volumes = {on(boot, 90)}; // All there is.
        QCOMPARE(details.fullest()->name, boot);
        details.volumes = {on(boot, 90), on(u"/"_s, 6)};
        details.volumes->back().space.reset(); // Not known yet: no wrong one for a moment.
        QVERIFY(!details.fullest() && details.fullestUncertain());
        // A boot partition without a number is missing only where it counts.
        details.volumes = {on(u"/"_s, 6), on(boot, 90)};
        QVERIFY(!details.fullestUncertain());
        details.volumes->back().space.reset();
        QVERIFY(!details.fullestUncertain());
        details.volumes->removeFirst();
        QVERIFY(details.fullestUncertain());
        // Not the only one when a pool may be there as well.
        details.volumes = {on(boot, 90)};
        details.unplaced = true;
        QVERIFY(!details.fullest() && !details.fullestUncertain());
        details.volumes->append(on(u"/"_s, 6));
        QCOMPARE(details.fullest()->name, u"/"_s);
        details.unplaced = false;
    }
    for (const auto &other : {u"/bootleg"_s, u"/mnt/boot"_s, u"/efi2"_s}) {
        details.volumes = {on(u"/"_s, 6), on(other, 90)};
        QCOMPARE(details.fullest()->name, other);
    }
}

void DiskPageTest::temperatures()
{
    using Level = DiskTemperature::Level;
    const auto level = [](int now, std::optional<int> warning, std::optional<int> critical) {
        return DiskTemperature{now, warning, critical, 0}.level();
    };
    QCOMPARE(level(74, 90, 94), Level::Normal);
    QCOMPARE(level(75, 90, 94), Level::Warm);
    QCOMPARE(level(89, 90, 94), Level::Warm);
    QCOMPARE(level(90, 90, 94), Level::Hot);
    QCOMPARE(level(79, {}, 80), Level::Normal);
    QCOMPARE(level(80, {}, 80), Level::Hot);
    QCOMPARE(level(82, 100, 80), Level::Hot); // Contradictory warning.
    QCOMPARE(level(79, 90, 80), Level::Normal); // Which isn't used for anything.
    QCOMPARE(level(79, 80, {}), Level::Warm);
    QCOMPARE(level(120, {}, {}), Level::Normal);
}

void DiskPageTest::heading()
{
    Preview f;
    f.page.select(f.id(2));
    QCOMPARE(f.find("diskType")->text(), u"NVMe SSD"_s);
    QCOMPARE(f.text("diskModel"), u"WD Black SN850X 4TB"_s); // No mount point.
    const auto tip = f.find("diskModel")->toolTip();
    QVERIFY(tip.contains(u"WD_BLACK SN850X 4000GB"_s) && tip.contains(u"/home"_s) && tip.contains(u"nvme0n1"_s));
}

// The moment the next value gets too old, to the millisecond.
void DiskPageTest::nextExpiry()
{
    Preview f;
    f.page.setDetails([&] {
        std::map<DiskId, DiskDetails> none;
        for (int i = 1; i <= 6; ++i)
            none[f.id(i)] = {};
        return none;
    }());
    QVERIFY(!f.store.nextExpiry());
    const auto with = [](std::optional<qint64> heat, QList<qint64> spaces) {
        DiskDetails details;
        if (heat)
            details.temperature = DiskTemperature{40, {}, {}, *heat};
        details.volumes.emplace();
        for (const auto time : spaces) {
            details.volumes->append(Mockup::DiskPreview::volume(u"/x"_s, "ext4", 10, 5));
            details.volumes->back().spaceTimeMs = time;
        }
        details.volumes->append(Mockup::DiskPreview::volume(u"/none"_s, "nfs4", 0, 0)); // Has nothing to lose.
        return details;
    };
    // Two disks, and the oldest value in every place it can be.
    const QList<std::pair<DiskDetails, DiskDetails>> cases{{with(5000, {6000, 7000}), with({}, {8000})},
        {with(9000, {5000, 7000}), with(6000, {})}, {with(9000, {7000, 5000}), with({}, {})}, {with({}, {9000}), with(5000, {8000})}};
    for (const auto &[first, second] : cases) {
        f.page.setDetails({{f.id(1), first}, {f.id(2), second}});
        const auto next = f.store.nextExpiry();
        QCOMPARE(next, 35001);
        QVERIFY(!f.store.expireDetails(*next - 1));
        QCOMPARE(f.page.expireDetails(*next - 1), 35001);
        QVERIFY(f.store.expireDetails(*next));
        QVERIFY(*f.store.nextExpiry() > *next);
        QVERIFY(!f.page.expireDetails(100000));
    }
}

// The system disk becomes known while the page is open. It's shown then, unless
// the user has picked something in the list, even what was there already (#501).
void DiskPageTest::firstChoice_data()
{
    QTest::addColumn<int>("row"); // In the switcher.
    QTest::addColumn<bool>("keyboard");
    QTest::addColumn<int>("expected"); // 0: all disks.
    QTest::newRow("nothing") << -1 << false << 3;
    QTest::newRow("the same one") << 1 << false << 1;
    QTest::newRow("another") << 2 << false << 2;
    QTest::newRow("all") << 0 << false << 0;
    QTest::newRow("the same one, keyboard") << 1 << true << 1;
    QTest::newRow("opened and closed") << -1 << true << 3;
}

void DiskPageTest::firstChoice()
{
    QFETCH(int, row);
    QFETCH(bool, keyboard);
    const auto disk = [](quint64 n, std::optional<bool> system = {}) { Disk d; d.id = {n, n}; d.system = system; return d; };
    DiskStore store;
    DiskPage page(store);
    page.setInventory({{disk(1), disk(2), disk(3)}, 0});
    page.resize(590, 590);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    auto *box = page.findChild<QComboBox *>(u"diskSwitcher"_s);
    if (row >= 0 || keyboard) {
        box->showPopup();
        auto *list = box->view();
        QTRY_VERIFY(list->isVisible());
        const auto item = list->model()->index(std::max(row, 0), 0);
        QTest::qWait(QApplication::doubleClickInterval() + 50); // A popup ignores the click that opened it.
        if (keyboard)
            QTest::keyClick(list, row < 0 ? Qt::Key_Escape : Qt::Key_Return);
        else
            QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(item).center());
        QTRY_VERIFY(!list->isVisible());
    }
    page.setInventory({{disk(3, true), disk(1, false), disk(2, false)}, 0});
    QTEST(store.selected() ? int(store.selected()->id.node) : 0, "expected");
    QCOMPARE(store.showsAll(), row == 0);
}

// Mounts and temperatures arrive later and often. The switcher's list may be open.
void DiskPageTest::lateDetails()
{
    Preview f;
    f.page.select(f.id(2));
    auto *box = f.find<QComboBox>("diskSwitcher");
    int rebuilt = 0;
    connect(box->model(), &QAbstractItemModel::rowsRemoved, this, [&] { ++rebuilt; });
    connect(box->model(), &QAbstractItemModel::modelReset, this, [&] { ++rebuilt; });
    auto details = f.store.details(f.id(2));
    details.mainMount = u"/new/place"_s;
    f.page.setDetails({{f.id(2), details}});
    QVERIFY(f.find("diskModel")->toolTip().contains(u"/new/place"_s));
    QVERIFY(f.find("diskModel")->toolTip().contains(u"nvme0n1"_s));
    QVERIFY(box->itemData(2, Qt::ToolTipRole).toString().contains(u"/new/place"_s));
    details.temperature->timeMs += 10000;
    f.page.setDetails({{f.id(2), details}});
    QCOMPARE(rebuilt, 0);
    // Too old by the time it arrives.
    f.page.setDetails({{f.id(2), details}});
    f.page.expireDetails(details.temperature->timeMs + 30001);
    QVERIFY(!f.store.details(f.id(2)).temperature);
    f.page.setDetails({{f.id(2), details}});
    f.page.expireDetails(details.temperature->timeMs + 30000);
    QVERIFY(f.store.details(f.id(2)).temperature);
    // A warning above the critical limit is shown nowhere.
    details.temperature = DiskTemperature{82, 100, 80, Mockup::DiskEndMs};
    f.page.setDetails({{f.id(2), details}});
    const auto *label = f.find("diskTemperatureValue");
    QVERIFY(!label->toolTip().contains(u"100"_s) && label->toolTip().contains(u"80 °C"_s));
    QVERIFY(!label->accessibleDescription().contains(u"100"_s));
}

// Only a filesystem's own row may give the whole path.
void DiskPageTest::mountPrivacy()
{
    Preview f;
    DiskDetails details;
    DiskVolume volume;
    volume.name = u"Photos"_s;
    volume.path = u"/run/media/someone/Photos"_s;
    volume.space = DiskSpace{1000, 500, 500};
    volume.spaceTimeMs = Mockup::DiskEndMs;
    details.volumes = {volume};
    details.mainMount = volume.name;
    f.page.setDetails({{f.id(6), details}});
    f.page.select(f.id(6));
    QVERIFY(f.find("diskVolumeName")->toolTip().contains(u"someone"_s));
    QVERIFY(!f.find("diskVolumeName")->accessibleName().contains(u"someone"_s));
    QVERIFY(!f.find("diskModel")->toolTip().contains(u"someone"_s));
    QVERIFY(!f.find<QComboBox>("diskSwitcher")->itemData(6, Qt::ToolTipRole).toString().contains(u"someone"_s));
    f.page.selectAll();
    for (int column = 0; column < 6; ++column) {
        const auto cell = f.table()->model()->index(5, column);
        for (const int role : {int(Qt::DisplayRole), int(Qt::ToolTipRole), int(Qt::AccessibleTextRole)})
            QVERIFY(!cell.data(role).toString().contains(u"someone"_s));
    }
    QVERIFY(f.tip(5, 5).contains(u"Photos"_s));
}

void DiskPageTest::shorterList()
{
    Preview f;
    f.page.show();
    DiskDetails many;
    many.volumes.emplace();
    for (int i = 0; i < 11; ++i)
        many.volumes->append(Mockup::DiskPreview::volume(u"/mnt/%1"_s.arg(i), "ext4", 100, 10));
    f.page.setDetails({{f.id(4), many}});
    f.page.select(f.id(4));
    QCoreApplication::processEvents();
    auto *list = f.find<QScrollArea>("diskVolumes");
    auto *bar = list->verticalScrollBar();
    const auto seen = [&](const QWidget *widget) {
        return widget->isVisible() && list->viewport()->rect().contains(QRect(widget->mapTo(list->viewport(), QPoint()), widget->size()).center());
    };
    const auto names = f.page.findChildren<QLabel *>(u"diskVolumeName"_s);
    bar->setValue(bar->maximum());
    QVERIFY(bar->value() > 0 && !seen(names[0]) && seen(names[10]));
    f.page.select(f.id(2)); // One filesystem.
    QCoreApplication::processEvents();
    QCOMPARE(bar->maximum(), 0);
    QVERIFY(seen(names[0]));
    f.page.select(f.id(4));
    QCoreApplication::processEvents();
    QCOMPARE(bar->value(), 0);
    bar->setValue(bar->maximum());
    f.page.select(f.id(5)); // None at all.
    QCoreApplication::processEvents();
    QVERIFY(seen(f.find("diskNotMounted")));
    // The same disk keeps its place when a number changes, and loses it only
    // when the list gets shorter.
    f.page.select(f.id(4));
    QCoreApplication::processEvents();
    bar->setValue(bar->maximum());
    const int place = bar->value();
    many.volumes->front().space->used += 5;
    f.page.setDetails({{f.id(4), many}});
    QCoreApplication::processEvents();
    QCOMPARE(bar->value(), place);
    many.volumes->resize(2);
    f.page.setDetails({{f.id(4), many}});
    QCoreApplication::processEvents();
    QVERIFY(seen(names[0]) && seen(names[1]));
}

void DiskPageTest::switcher()
{
    Preview f;
    auto *box = f.find<QComboBox>("diskSwitcher");
    QCOMPARE(box->count(), 7);
    QCOMPARE(box->itemText(0), u"All disks"_s);
    QCOMPARE(box->itemText(1), u"Disk 1"_s);
    QCOMPARE(box->currentIndex(), 1); // Never All by itself.
    QVERIFY(box->itemData(3, Qt::ToolTipRole).toString().contains(u"/mnt/games"_s));
    box->setCurrentIndex(3);
    QCOMPARE(f.store.selected()->id, f.id(3));
    box->setCurrentIndex(0);
    QVERIFY(f.store.showsAll());
    QCOMPARE(f.find<QStackedWidget>("")->currentIndex(), 2);
}

void DiskPageTest::lastDisks()
{
    DiskStore none;
    DiskPage waiting(none);
    QCOMPARE(waiting.findChild<QLabel *>(u"diskEmpty"_s)->text(), QString()); // Not known yet.
    waiting.setInventory({});
    QCOMPARE(waiting.findChild<QLabel *>(u"diskEmpty"_s)->text(), u"No disks found"_s);
    Preview f;
    f.page.show();
    auto *box = f.find<QComboBox>("diskSwitcher");
    f.page.selectAll();
    f.page.setInventory(Mockup::DiskPreview::inventory(1));
    QVERIFY(!box->isVisible() && f.store.selected());
    QVERIFY(f.find("diskModel")->isVisible());
    f.page.setInventory({});
    QVERIFY(f.find("diskEmpty")->isVisible() && !f.find("diskModel")->isVisible());
    f.page.setInventory(Mockup::DiskPreview::inventory(2));
    QVERIFY(box->isVisible() && !f.store.showsAll());
    QCOMPARE(box->currentIndex(), 1);
}

void DiskPageTest::readings()
{
    Preview f;
    f.page.select(f.id(2));
    QVERIFY(f.text("diskActiveValue").endsWith(u'%'));
    QVERIFY(f.text("diskReadValue").endsWith(u"MB/s"_s));
    QCOMPARE(f.text("diskCapacityValue"), u"3.6 TB"_s);
    QCOMPARE(f.text("diskTemperatureValue"), u"41 °C"_s);
    QCOMPARE(f.text("diskSystemValue"), u"No"_s);
    f.page.select(f.id(1));
    QCOMPARE(f.text("diskSystemValue"), u"Yes"_s);
    f.page.select(f.id(4)); // No sensor: no row.
    QVERIFY(f.find("diskTemperatureValue")->isHidden() && f.find("diskTemperatureValueCaption")->isHidden());
    QCOMPARE(f.text("diskResponseValue"), u"—"_s);
    f.page.select(f.id(3));
    const auto *label = f.find("diskTemperatureValue");
    QVERIFY(label->palette().color(QPalette::WindowText) != f.page.palette().color(QPalette::WindowText));
    QVERIFY(label->toolTip().contains(u"90 °C"_s) && label->toolTip().contains(u"94 °C"_s));
}

void DiskPageTest::unknownReadings()
{
    Preview f;
    f.page.select(f.id(2));
    auto inventory = f.store.inventory();
    inventory.disks[1].counting = false;
    f.page.setInventory(inventory);
    QCOMPARE(f.text("diskActiveValue"), u"—"_s);
    QCOMPARE(f.text("diskReadValue"), u"—"_s);
    QCOMPARE(f.text("diskTotalReadValue"), u"—"_s);
    QCOMPARE(f.find("diskSpan")->text(), u"This disk doesn't report activity"_s);
    f.page.selectAll();
    for (const int column : {2, 3, 4})
        QCOMPARE(f.cell(1, column), u"—"_s);
    QVERIFY(f.cell(0, 2) != u"—"_s);
}

void DiskPageTest::totalsTips()
{
    Preview f;
    f.page.select(f.id(2));
    QCOMPARE(f.text("diskTotalReadValueCaption"), u"Data read"_s);
    QCOMPARE(f.text("diskTotalWrittenValueCaption"), u"Data written"_s);
    QVERIFY(f.find("diskTotalReadValue")->toolTip().contains(u"read from this disk since boot"_s));
    QVERIFY(f.find("diskTotalWrittenValue")->toolTip().contains(u"written to this disk since boot"_s));
}

void DiskPageTest::overviewCells()
{
    Preview f;
    f.page.selectAll();
    QCOMPARE(f.table()->model()->rowCount(), 6);
    QCOMPARE(f.cell(1, 0), u"2"_s);
    QCOMPARE(f.cell(1, 1), u"WD Black SN850X 4TB"_s);
    QCOMPARE(f.cell(0, 5), u"/"_s); // Not the fuller /boot.
    // A boot partition that can't be checked isn't worth a remark (#491).
    const auto original = f.store.details(f.id(1));
    auto details = original;
    QCOMPARE(details.volumes->back().name, u"/boot"_s);
    details.volumes->back().space.reset();
    f.page.setDetails({{f.id(1), details}});
    QVERIFY(f.tip(0, 5).contains(u"ext4"_s) && !f.tip(0, 5).contains(u"couldn't be checked"_s));
    details.volumes->front().space.reset();
    f.page.setDetails({{f.id(1), details}});
    QVERIFY(f.cell(0, 5) == u"—" && f.tip(0, 5).contains(u"couldn't be checked"_s));
    f.page.setDetails({{f.id(1), original}});
    // The header says what Fullest means, and pointing at it shows that.
    f.page.show();
    QCoreApplication::processEvents();
    auto *header = f.table()->header();
    const auto pointAt = [&](int column) {
        QToolTip::hideText();
        const QPoint place(header->sectionViewportPosition(column) + 10, header->height() / 2);
        QHelpEvent help(QEvent::ToolTip, place, header->viewport()->mapToGlobal(place));
        QCoreApplication::sendEvent(header->viewport(), &help);
        return QToolTip::isVisible() ? QToolTip::text() : QString();
    };
    QVERIFY(pointAt(5).contains(u"The most used partition"_s));
    QVERIFY(header->model()->headerData(5, Qt::Horizontal, Qt::AccessibleDescriptionRole).toString().contains(u"unless it's the only one"_s));
    for (int column = 0; column < 5; ++column)
        QVERIFY(header->model()->headerData(column, Qt::Horizontal, Qt::ToolTipRole).isNull());
    QToolTip::hideText();
    QVERIFY(f.tip(0, 1).contains(u'/') && !f.tip(0, 1).contains(u"/boot"_s)); // The main mount.
    QVERIFY(!f.tip(0, 5).contains(u"/boot"_s) && f.tip(0, 5).contains(u"ext4"_s));
    QCOMPARE(f.cell(4, 5), QString()); // Nothing mounted.
    QCOMPARE(f.cell(5, 5), u"—"_s); // Mounted, but not measured.
    QVERIFY(f.tip(5, 5).contains(u"couldn't be checked"_s));
    const auto spoken = f.table()->model()->index(3, 5).data(Qt::AccessibleTextRole).toString();
    QCOMPARE(spoken, u"/srv/backup, 97% full"_s);
}

void DiskPageTest::overviewOpens_data()
{
    QTest::addColumn<bool>("keyboard");
    QTest::newRow("mouse") << false;
    QTest::newRow("keyboard") << true;
}

void DiskPageTest::overviewOpens()
{
    QFETCH(bool, keyboard);
    Preview f;
    f.page.selectAll();
    f.page.show();
    auto *table = f.table();
    if (keyboard) {
        f.page.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&f.page));
        table->setFocus(Qt::TabFocusReason);
        QCOMPARE(table->currentIndex().row(), 0);
        QTest::keyClick(table, Qt::Key_Down);
        QTest::keyClick(table, Qt::Key_Down);
        QTest::keyClick(table, Qt::Key_Return);
    } else {
        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualRect(table->model()->index(2, 1)).center());
    }
    QCOMPARE(f.store.selected()->id, f.id(3));
    QCOMPARE(f.find<QComboBox>("diskSwitcher")->currentIndex(), 3);
    QVERIFY(f.find("diskModel")->isVisible());
}

// A reading that changes nothing visible must not repaint the table.
void DiskPageTest::overviewQuiet()
{
    Preview f;
    f.page.selectAll();
    int changes = 0;
    connect(f.table()->model(), &QAbstractItemModel::dataChanged, this, [&] { ++changes; });
    connect(f.table()->model(), &QAbstractItemModel::modelReset, this, [&] { changes += 100; });
    DiskCounters idle;
    idle = *f.store.series(f.id(4))->counters;
    idle.sampledAt += 500ms;
    f.page.applySample({{idle.id, idle}}, 500ms, false, false, Mockup::DiskEndMs + 500);
    QCOMPARE(changes, 0);
    idle.sampledAt += 500ms;
    idle.readSectors += 4096;
    idle.busyMs += 250;
    f.page.applySample({{idle.id, idle}}, 500ms, false, false, Mockup::DiskEndMs + 1000);
    QCOMPARE(changes, 2); // Active and Read.
}

void DiskPageTest::filesystems()
{
    Preview f;
    f.page.show();
    f.page.select(f.id(4));
    QCoreApplication::processEvents();
    const auto names = f.page.findChildren<QLabel *>(u"diskVolumeName"_s);
    QCOMPARE(names.size(), 4); // Every filesystem has a row.
    auto *list = f.find<QScrollArea>("diskVolumes");
    QVERIFY(list->verticalScrollBar()->maximum() > 0 && list->focusPolicy() == Qt::StrongFocus);
    QTest::keyClick(list, Qt::Key_Down);
    QVERIFY(list->verticalScrollBar()->value() > 0);
    const int height = list->height();
    const auto *graph = f.find<QWidget>("diskActiveGraph");
    const auto graphs = graph->geometry();
    f.page.select(f.id(2));
    QCoreApplication::processEvents();
    QCOMPARE(list->height(), height); // Switching disks moves nothing.
    QCOMPARE(graph->geometry(), graphs);
    QVERIFY(list->focusPolicy() == Qt::NoFocus);
    QCOMPARE(names[0]->accessibleName(), u"/home"_s);
    QVERIFY(names[1]->isHidden());
    QCOMPARE(f.text("diskVolumeText"), u"614 GB of 3.6 TB (18%)"_s);
    QVERIFY(!f.find("diskNotMounted")->isVisible());
    f.page.select(f.id(5));
    QVERIFY(f.find("diskNotMounted")->isVisible());
    f.page.setDetails({{f.id(5), DiskDetails()}});
    QVERIFY(!f.find("diskNotMounted")->isVisible()); // Not known isn't "not mounted".
    // Nor is a pool that may be on it.
    DiskDetails pool;
    pool.volumes.emplace();
    pool.unplaced = true;
    f.page.setDetails({{f.id(5), pool}});
    const auto *note = f.find<QLabel>("diskNotMounted");
    QVERIFY(note->isVisible() && !note->toolTip().isEmpty());
    QCOMPARE(note->text(), u"Can't tell if it's mounted"_s);
    pool.unplaced = false;
    f.page.setDetails({{f.id(5), pool}});
    QVERIFY(note->isVisible() && note->toolTip().isEmpty());
    QCOMPARE(note->text(), u"Not mounted"_s);
    f.page.select(f.id(6));
    QCOMPARE(f.text("diskVolumeText"), QString()); // The name only.
    QVERIFY(names[0]->isVisible());
}

void DiskPageTest::untrustedText()
{
    Preview f;
    auto inventory = f.store.inventory();
    inventory.disks[1].model = u"<b>Bold</b> <img src=x>"_s;
    f.page.setInventory(inventory);
    f.page.select(f.id(2));
    QCOMPARE(f.find("diskModel")->textFormat(), Qt::PlainText);
    QVERIFY(f.find("diskModel")->toolTip().contains(u"&lt;b&gt;Bold"_s));
    QVERIFY(f.find<QComboBox>("diskSwitcher")->itemData(2, Qt::ToolTipRole).toString().contains(u"&lt;b&gt;"_s));
    f.page.selectAll();
    QVERIFY(f.tip(1, 1).contains(u"&lt;b&gt;"_s));
}

void DiskPageTest::namesFit()
{
    Preview f;
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    auto *table = f.table();
    int total = 0;
    for (int column = 0; column < 6; ++column)
        total += table->columnWidth(column);
    QCOMPARE(total, table->viewport()->width());
    QVERIFY2(table->columnWidth(1) >= table->fontMetrics().horizontalAdvance(u"WD Black SN850X 4TB"_s) + 8,
             qPrintable(QString::number(table->columnWidth(1))));
}

namespace
{
QList<int> widths(const QTreeView *table)
{
    QList<int> result;
    for (int column = 0; column < 6; ++column)
        result << table->columnWidth(column);
    return result;
}

int sum(const QList<int> &values) { return std::accumulate(values.begin(), values.end(), 0); }

// Drags the divider after a column with the mouse, like the user.
void drag(QTreeView *table, int column, int by)
{
    auto *header = table->header();
    const QPoint start(header->sectionViewportPosition(column) + header->sectionSize(column) - 1, header->height() / 2);
    QTest::mousePress(header->viewport(), Qt::LeftButton, {}, start);
    for (const int step : {by / 2, by})
        QTest::mouseMove(header->viewport(), start + QPoint(step, 0));
    QTest::mouseRelease(header->viewport(), Qt::LeftButton, {}, start + QPoint(by, 0));
}
}

void DiskPageTest::headingsWithLargeFonts_data()
{
    QTest::addColumn<QString>("family"); // Empty for the default font.
    QTest::addColumn<int>("points");
    QTest::addColumn<int>("floor"); // The page's smallest width with this font, without the window's margins.
    // averageCharWidth() of SF Pro is about twice the width of its letters.
    for (const auto &family : {QString(), u"SF Pro Text"_s, u"Noto Sans"_s}) {
        if (!family.isEmpty() && !QFontDatabase::hasFamily(family))
            continue;
        for (const auto &[points, floor] : {std::pair{10, 516}, {12, 541}, {14, 598}, {16, 639}})
            QTest::addRow("%s-%d", family.isEmpty() ? "default" : qPrintable(family), points) << family << points << floor;
    }
}

// Names give way in a tight window, but no heading and no number.
void DiskPageTest::headingsWithLargeFonts()
{
    QFETCH(QString, family);
    QFETCH(int, points);
    QFETCH(int, floor);
    const auto font = QApplication::font();
    const auto restore = qScopeGuard([&] { QApplication::setFont(font); });
    auto large = family.isEmpty() ? font : QFont(family);
    large.setPointSize(points);
    QApplication::setFont(large);
    Preview f;
    f.page.resize(floor, 560);
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    const auto *table = f.table();
    const auto *header = table->header();
    QVERIFY(!header->highlightSections()); // Never bold.
    const int margin = 2 * header->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
    for (int column = 0; column < 6; ++column) {
        const auto text = table->model()->headerData(column, Qt::Horizontal).toString();
        QVERIFY2(header->fontMetrics().horizontalAdvance(text) + margin <= table->columnWidth(column), qPrintable(text));
    }
    const int cell = 2 * (table->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, table) + 1);
    for (int row = 0; row < table->model()->rowCount(); ++row) {
        for (const int column : {0, 2, 3, 4})
            QVERIFY2(table->fontMetrics().horizontalAdvance(f.cell(row, column)) + cell <= table->columnWidth(column), qPrintable(f.cell(row, column)));
    }
    // Room for any rate, also with a scroll bar.
    f.page.resize(floor - table->style()->pixelMetric(QStyle::PM_ScrollBarExtent), 560);
    QCoreApplication::processEvents();
    for (const int column : {3, 4})
        QVERIFY2(table->fontMetrics().horizontalAdvance(u"1023 MB/s"_s) + cell <= table->columnWidth(column), qPrintable(QString::number(table->columnWidth(column))));
}

void DiskPageTest::nothingCutOff_data()
{
    QTest::addColumn<int>("width");
    // The page's floor (AGENTS and plan: W_page), its usual width, and wider.
    for (const int width : {548, 584, 700, 1000, 2000})
        QTest::addRow("%d", width) << width;
}

// The user's wish: all of it readable, and the rest of the width for Fullest.
void DiskPageTest::nothingCutOff()
{
    QFETCH(int, width);
    Preview f;
    f.page.resize(width, 560);
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    const auto *table = f.table();
    const auto *model = table->model();
    const auto metrics = table->fontMetrics();
    const int margin = 2 * (table->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, table) + 1);
    for (int row = 0; row < model->rowCount(); ++row) {
        for (int column = 0; column < 5; ++column) {
            const auto text = f.cell(row, column);
            QVERIFY2(metrics.horizontalAdvance(text) + margin <= table->columnWidth(column), qPrintable(text));
        }
        const auto mount = f.cell(row, 5) + u" 100%"_s;
        QVERIFY2(metrics.horizontalAdvance(mount) + 20 <= table->columnWidth(5), qPrintable(mount));
    }
    for (const auto &most : {u"1023 MB/s"_s, u"1023 KB/s"_s})
        QVERIFY(metrics.horizontalAdvance(most) + margin <= std::min(table->columnWidth(3), table->columnWidth(4)));
    for (const auto &most : {u"100%"_s, u"< 1%"_s})
        QVERIFY(metrics.horizontalAdvance(most) + margin <= table->columnWidth(2));
    int others = 0;
    for (int column = 0; column < 5; ++column)
        others += table->columnWidth(column);
    QCOMPARE(table->columnWidth(5), table->viewport()->width() - others);
    if (width >= 1000)
        QVERIFY(table->columnWidth(5) > others / 2);
}

// Wide enough to read, and everything else goes to the bars.
void DiskPageTest::fullestGrows()
{
    Preview f;
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    auto *table = f.table();
    const auto normal = widths(table);
    const auto text = [&](const QString &sample) { return table->fontMetrics().horizontalAdvance(sample); };
    QVERIFY(normal[1] >= text(u"WD Black SN850X 4TB"_s) + 8);
    for (const int extra : {1, 150, 900}) {
        f.page.resize(584 + extra, 560);
        QCoreApplication::processEvents();
        auto expected = normal;
        expected[5] += extra;
        QCOMPARE(widths(table), expected);
    }
    // Narrower than the app allows: the names shorten, never a number.
    f.page.resize(440, 560);
    QCoreApplication::processEvents();
    const auto narrow = widths(table);
    QVERIFY(narrow[1] < normal[1]);
    QCOMPARE(narrow.sliced(2, 3), normal.sliced(2, 3));
    QVERIFY(std::abs(narrow[5] - narrow[1]) <= 1); // Both names share what is left.
    QCOMPARE(sum(narrow), table->viewport()->width());
    // A long mount point gets its room from the empty space, not from Disk.
    f.page.resize(660, 560);
    auto details = f.store.details(f.id(4));
    details.volumes->back().name = u"/var/lib/containers"_s;
    auto &space = *details.volumes->back().space;
    space.used = space.bytes - 1000;
    space.available = 1000;
    f.page.setDetails({{f.id(4), details}});
    QCoreApplication::processEvents();
    QCOMPARE(f.cell(3, 5), u"/var/lib/containers"_s);
    QVERIFY(table->columnWidth(5) >= text(u"/var/lib/containers 100%"_s) + 20);
    QCOMPARE(table->columnWidth(1), normal[1]);
    // A longer name gets its room when there is some.
    f.page.resize(1100, 560);
    auto inventory = f.store.inventory();
    inventory.disks[4].model = u"A hard disk with quite a long model name"_s;
    f.page.setInventory(inventory);
    QCoreApplication::processEvents();
    QVERIFY(table->columnWidth(1) >= text(inventory.disks[4].model) + 8);
    QCOMPARE(sum(widths(table)), table->viewport()->width());
    // But not over a width the user chose.
    drag(table, 1, -60);
    const auto chosen = widths(table);
    inventory.disks[4].model += u" and longer"_s;
    f.page.setInventory(inventory);
    QCOMPARE(widths(table), chosen);
}

void DiskPageTest::columnDrag()
{
    Preview f;
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    auto *table = f.table();
    const auto before = widths(table);
    for (int column = 0; column < 5; ++column) {
        const auto old = widths(table);
        drag(table, column, column == 1 ? -30 : 12);
        const auto now = widths(table);
        QCOMPARE(sum(now), table->viewport()->width()); // Fills the table, no sideways scrolling.
        QCOMPARE(now[column] - old[column], column == 1 ? -30 : 12);
        QCOMPARE(now[5] - old[5], column == 1 ? 30 : -12); // Fullest makes up for it.
        for (int other = 0; other < 5; ++other) {
            if (other != column)
                QCOMPARE(now[other], old[other]);
        }
    }
    const auto chosen = widths(table);
    QVERIFY(chosen != before);
    // Readings, other disks and a wider window keep the choice.
    f.page.select(f.id(2));
    f.page.selectAll();
    f.page.setInventory(Mockup::DiskPreview::inventory(4));
    QCOMPARE(widths(table), chosen);
    f.page.resize(f.page.width() + 100, f.page.height());
    QCoreApplication::processEvents();
    auto wider = chosen;
    wider[5] += 100;
    QCOMPARE(widths(table), wider);
    // Too narrow for a while, then back.
    f.page.resize(300, f.page.height());
    QCoreApplication::processEvents();
    QCOMPARE(sum(widths(table)), table->viewport()->width());
    f.page.resize(684, f.page.height());
    QCoreApplication::processEvents();
    QCOMPARE(widths(table), wider);
}

// A column dragged wide in a large window must not push the others out of a
// small one.
void DiskPageTest::columnNarrowed_data()
{
    QTest::addColumn<int>("column");
    for (int column = 0; column < 5; ++column)
        QTest::addRow("column %d", column) << column;
    QTest::newRow("all of them") << -1;
}

void DiskPageTest::columnNarrowed()
{
    QFETCH(int, column);
    Preview f;
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    auto *table = f.table();
    const auto natural = widths(table);
    f.page.resize(1450, 560);
    QCoreApplication::processEvents();
    for (int i = 0; i < 5; ++i) {
        if (column < 0 || column == i)
            drag(table, i, column < 0 ? 120 : 610);
    }
    const auto chosen = widths(table);
    QVERIFY(chosen != natural);
    for (const int width : {1449, 1000, 700, 584, 548, 440, 300}) {
        f.page.resize(width, 560);
        QCoreApplication::processEvents();
        const auto now = widths(table);
        QCOMPARE(sum(now), table->viewport()->width());
        for (int i = 0; i < 6; ++i) {
            QVERIFY2(now[i] >= 20, qPrintable(u"%1 at %2"_s.arg(i).arg(width)));
            QVERIFY(table->viewport()->rect().contains(QPoint(table->columnViewportPosition(i) + 10, 5)));
        }
        if (width < 548)
            continue;
        // The numbers stay readable, and so do both names before any column
        // keeps space it has no text for.
        for (const int i : {0, 2, 3, 4})
            QVERIFY(now[i] >= natural[i]);
        const int spare = now[0] - natural[0] + now[2] - natural[2] + now[3] - natural[3] + now[4] - natural[4];
        if (column != 1 && column >= 0 && spare > 0)
            QVERIFY(now[1] >= natural[1]);
    }
    // And back to what was chosen once there is room.
    f.page.resize(1450, 560);
    QCoreApplication::processEvents();
    QCOMPARE(widths(table), chosen);
}

// What an earlier drag did to Fullest is forgotten once it's wide again.
void DiskPageTest::columnRegrown()
{
    Preview f;
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    auto *table = f.table();
    const auto natural = widths(table);
    const auto resize = [&](int width) {
        f.page.resize(width, 560);
        QCoreApplication::processEvents();
        return widths(table);
    };
    resize(1450);
    drag(table, 1, 1200);
    QVERIFY(table->columnWidth(5) < 40);
    drag(table, 1, natural[1] - table->columnWidth(1));
    drag(table, 0, 610);
    for (int width = 1450; width >= 548; width -= 41) // All the way, not only at the end.
        QVERIFY2(resize(width)[5] >= 130, qPrintable(QString::number(width)));
    auto narrow = resize(548);
    QCOMPARE(narrow.sliced(1, 4), natural.sliced(1, 4));
    QVERIFY2(narrow[5] >= 130, qPrintable(QString::number(narrow[5])));
    // The first column takes everything, and Fullest gets back what it needs.
    resize(1450);
    drag(table, 0, 1200);
    QVERIFY(table->columnWidth(5) < 40);
    narrow = resize(548);
    QVERIFY2(narrow[5] >= 130, qPrintable(QString::number(narrow[5])));
    // Both names tiny and the first column wide: no number is cut.
    resize(1450);
    drag(table, 1, -1000);
    drag(table, 0, 500 - table->columnWidth(0));
    narrow = resize(548);
    for (const int i : {2, 3, 4})
        QVERIFY2(narrow[i] >= natural[i], qPrintable(QString::number(i)));
    // Smaller than the window ever gets: still something to grab.
    resize(1450);
    drag(table, 1, 1200);
    for (const int width : resize(140))
        QVERIFY2(width >= 20, qPrintable(QString::number(width)));
    // Another font starts afresh, as if nothing had ever been dragged.
    auto font = f.page.font();
    font.setPointSizeF(font.pointSizeF() + 1);
    f.page.setFont(font);
    Preview fresh;
    fresh.page.setFont(font);
    fresh.page.selectAll();
    fresh.page.show();
    for (const int width : {1000, 600, 560, 520, 480, 440}) {
        fresh.page.resize(width, 560);
        QCOMPARE(resize(width), widths(fresh.table()));
    }
}

// Any drags, then a window that shrinks and grows by single pixels.
void DiskPageTest::columnSteps()
{
    QRandomGenerator random(487);
    int squeezed = 0;
    for (int round = 0; round < 60; ++round) {
        Preview f;
        f.page.selectAll();
        f.page.show();
        QCoreApplication::processEvents();
        auto *table = f.table();
        const auto natural = widths(table);
        const int start = 560 + random.bounded(900);
        f.page.resize(start, 560);
        QCoreApplication::processEvents();
        f.page.setUpdatesEnabled(false); // Only the widths matter here.
        QStringList did;
        for (int i = random.bounded(1, 7); i > 0; --i) {
            const int column = random.bounded(5), by = random.bounded(-700, 900);
            did << u"%1 by %2"_s.arg(column).arg(by);
            drag(table, column, by);
        }
        const auto chosen = widths(table);
        auto last = chosen;
        const auto check = [&](int width) {
            f.page.resize(width, 560);
            QCoreApplication::processEvents();
            const auto now = widths(table);
            const auto where = qPrintable(u"%1 from %2, %3: %4"_s.arg(width).arg(start).arg(did.join(u", "_s))
                                          .arg(QDebug::toString(now)));
            QVERIFY2(sum(now) == table->viewport()->width(), where);
            for (int i = 0; i < 6; ++i) {
                QVERIFY2(now[i] >= 20, where);
                QVERIFY2(std::abs(now[i] - last[i]) <= 3, where); // Nothing jumps.
            }
            if (width >= 548) {
                for (const int i : {0, 2, 3, 4}) // Never cut, except by the user.
                    QVERIFY2(now[i] >= std::min(natural[i], chosen[i]), where);
            }
            last = now;
        };
        for (int width = start; width >= 300; --width)
            check(width);
        if (QTest::currentTestFailed())
            return;
        // At the smallest window nobody has empty space while a name is short of it.
        f.page.resize(548, 560);
        QCoreApplication::processEvents();
        const auto small = widths(table);
        int spare = 0;
        for (const int i : {0, 2, 3, 4})
            spare += std::max(0, small[i] - natural[i]);
        const int missing = sum(chosen) - sum(small);
        if (spare > 0 && missing > 130) {
            ++squeezed;
            QVERIFY2(small[5] >= 130, qPrintable(did.join(u", "_s) + QDebug::toString(small)));
        }
        f.page.resize(300, 560);
        QCoreApplication::processEvents();
        last = widths(table);
        for (int width = 300; width <= start; ++width)
            check(width);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(widths(table), chosen);
    }
    QVERIFY(squeezed >= 3);
}

void DiskPageTest::columnLimits()
{
    Preview f;
    f.page.selectAll();
    f.page.show();
    QCoreApplication::processEvents();
    auto *table = f.table();
    for (const int by : {-2000, 2000}) {
        for (int column = 0; column < 5; ++column) {
            drag(table, column, by);
            QCOMPARE(sum(widths(table)), table->viewport()->width());
            for (const int width : widths(table))
                QVERIFY2(width >= 20, qPrintable(QString::number(width))); // Always left to grab.
        }
    }
    // The table's own edge isn't a divider.
    const auto old = widths(table);
    drag(table, 5, -40);
    QCOMPARE(widths(table), old);
    // A double click fits the contents.
    auto *header = table->header();
    const QPoint divider(header->sectionViewportPosition(1) + header->sectionSize(1) - 1, header->height() / 2);
    QTest::mouseDClick(header->viewport(), Qt::LeftButton, {}, divider);
    QCOMPARE(sum(widths(table)), table->viewport()->width());
    QVERIFY(table->columnWidth(1) >= table->fontMetrics().horizontalAdvance(u"WD Black SN850X 4TB"_s)
            || table->columnWidth(2) < 60);
}

void DiskPageTest::windowHeight()
{
    QTemporaryDir folder;
    const auto paths = Mockup::memoryFixturePaths(folder);
    QVERIFY(paths);
    AboutWindow window(*paths);
    auto &store = Mockup::DiskPreview::open(window);
    auto *page = window.findChild<DiskPage *>();
    auto *pages = qobject_cast<QStackedWidget *>(page->parentWidget());
    window.show();
    Mockup::DiskPreview::populate(*page, store);
    QCoreApplication::processEvents();
    const int available = window.minimumHeight() - (window.height() - pages->height());
    QVERIFY2(page->minimumSizeHint().height() <= available,
             qPrintable(u"page needs %1, smallest window has %2"_s.arg(page->minimumSizeHint().height()).arg(available)));
    QVERIFY(page->minimumSizeHint().width() <= 548);
}

void DiskPageTest::rightToLeft()
{
    Preview f;
    f.page.setLayoutDirection(Qt::RightToLeft);
    f.page.select(f.id(2));
    f.page.show();
    QCoreApplication::processEvents();
    QVERIFY(f.find("diskModel")->x() < f.find("diskType")->x());
    f.page.selectAll();
    QVERIFY(!f.page.grab().isNull());
}

void DiskPageTest::detached()
{
    Preview f;
    f.page.select(f.id(2));
    f.page.detachHistory();
    f.store.setInventory(Mockup::DiskPreview::inventory(1)); // Drops the shown ring.
    f.page.show();
    QVERIFY(!f.page.grab().isNull());
    f.page.showStore();
    QCOMPARE(f.text("diskModel"), u"Samsung 990 PRO 4TB"_s);
    QVERIFY(!f.page.grab().isNull());
}

QTEST_MAIN(DiskPageTest)
#include "diskpage-test.moc"
