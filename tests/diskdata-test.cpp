// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "data/detached_p.h"
#include "disk/diskpools.h"
#include "disk/diskscanner.h"

#include <QDir>
#include <QElapsedTimer>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>
#include <thread>
#include <condition_variable>
#include <mutex>
#include <pthread.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
std::atomic<ino_t> unplugged = 0; // Inode of a stat file whose disk is gone.
bool gone(int fd)
{
    struct stat info{};
    return unplugged && ::fstat(fd, &info) == 0 && unplugged == info.st_ino;
}

QByteArray statLine(quint64 reads, quint64 readSectors, quint64 readMs, quint64 writes, quint64 writtenSectors,
                    quint64 writeMs, quint64 busyMs, const QByteArray &rest = " 9 9 9 9 9 9")
{
    const auto n = [](quint64 value) { return QByteArray::number(value).rightJustified(8) + ' '; };
    return n(reads) + n(7) + n(readSectors) + n(readMs) + n(writes) + n(8) + n(writtenSectors) + n(writeMs) + n(3)
        + n(busyMs) + n(1234) + rest + '\n';
}

struct Fixture {
    QTemporaryDir root;
    SystemPaths paths;
    std::chrono::nanoseconds now = 100s;
    quint64 nextSequence = 1;

    Fixture()
    {
        paths.root = root.path();
        QDir().mkpath(path(u"sys/block"_s));
        QDir().mkpath(path(u"sys/bus"_s));
    }

    QString path(const QString &relative) const { return paths.path(relative); }

    void write(const QString &file, const QByteArray &text) const
    {
        QDir().mkpath(QFileInfo(path(file)).path());
        QFile out(path(file));
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(text);
    }

    // Makes nested folders. "pci@0000:01:00.0" also puts one on a bus.
    QString device(const QStringList &parts) const
    {
        QString folder = u"sys/devices"_s;
        for (auto part : parts) {
            const auto colon = part.indexOf(u'@');
            const auto bus = colon < 0 ? QString() : part.first(colon);
            folder += u'/' + part.sliced(colon + 1);
            QDir().mkpath(path(folder));
            if (!bus.isEmpty()) {
                QDir().mkpath(path(u"sys/bus/"_s + bus));
                if (!QFileInfo::exists(path(folder + u"/subsystem"_s)))
                    QFile::link(path(u"sys/bus/"_s + bus), path(folder + u"/subsystem"_s));
            }
        }
        return folder;
    }

    void disk(const QString &name, const QStringList &parent, bool link = true)
    {
        const auto device = this->device(parent);
        const auto folder = device + u"/block/"_s + name;
        write(folder + u"/size"_s, "2000\n");
        write(folder + u"/hidden"_s, "0\n");
        write(folder + u"/removable"_s, "0\n");
        write(folder + u"/events"_s, "\n");
        write(folder + u"/diskseq"_s, QByteArray::number(nextSequence++) + '\n');
        write(folder + u"/stat"_s, statLine(10, 100, 5, 20, 200, 6, 50));
        write(folder + u"/queue/rotational"_s, "0\n");
        write(folder + u"/queue/iostats"_s, "1\n");
        if (link)
            QVERIFY(QFile::link(path(device), path(folder + u"/device"_s)));
        QVERIFY(QFile::link(path(folder), path(u"sys/block/"_s + name)));
    }

    void set(const QString &name, const QString &field, const QByteArray &text) const
    {
        write(u"sys/block/"_s + name + u'/' + field, text);
    }

    void remove(const QString &name)
    {
        const auto folder = QFileInfo(path(u"sys/block/"_s + name)).canonicalFilePath();
        QVERIFY(QFile::remove(path(u"sys/block/"_s + name)));
        QVERIFY(QDir(folder).removeRecursively());
    }

    void nvme(const QString &name, const QString &pci, const QString &controller, const QByteArray &transport = "pcie")
    {
        disk(name, {u"pci0000:00"_s, u"pci@"_s + pci, u"nvme"_s, controller});
        write(u"sys/block/"_s + name + u"/device/transport"_s, transport + '\n');
    }

    QByteArrayList names() const
    {
        QByteArrayList result;
        const auto inventory = listDisks(paths);
        if (inventory) {
            for (const auto &disk : inventory->disks)
                result << disk.kernelName;
        }
        return result;
    }
    DiskCollector::Clock clock() { return [this] { return now; }; }
};

// Partitions, stacks and mounts on top of the disks.
struct MountFixture : Fixture {
    int minors = 16;
    QByteArray mountinfo;
    int mountId = 20;
    QMap<int, QByteArray> places;

    void number(const QString &folder)
    {
        write(folder + u"/dev"_s, "8:" + QByteArray::number(minors) + '\n');
        QDir().mkpath(path(u"sys/dev/block"_s));
        QVERIFY(QFile::link(path(folder), path(u"sys/dev/block/8:%1"_s.arg(minors))));
        numbers[QFileInfo(folder).fileName()] = minors++;
    }

    void partition(const QString &disk, const QString &name, int sectors = 1000)
    {
        const auto folder = canonical(u"sys/block/"_s + disk) + u'/' + name;
        write(folder + u"/partition"_s, "1\n");
        write(folder + u"/size"_s, QByteArray::number(sectors) + '\n');
        number(folder);
    }

    void stack(const QString &name, const QStringList &below)
    {
        const auto folder = u"sys/devices/virtual/block/"_s + name;
        write(folder + u"/size"_s, "1000\n");
        QDir().mkpath(path(folder + u"/slaves"_s));
        for (const auto &part : below) {
            const auto link = u"sys/dev/block/8:%1"_s.arg(numbers.value(part));
            QVERIFY(QFile::link(QFileInfo(path(link)).canonicalFilePath(), path(folder + u"/slaves/"_s + part)));
        }
        number(folder);
    }

    QString canonical(const QString &relative) const
    {
        return QDir(paths.root).relativeFilePath(QFileInfo(path(relative)).canonicalFilePath());
    }

    // Device is a name from above, or a whole "0:50".
    int mount(const QString &device, const QByteArray &where, const QByteArray &type, const QByteArray &source = "/dev/x",
              const QByteArray &root = "/")
    {
        const auto number = numbers.contains(device) ? "8:" + QByteArray::number(numbers.value(device)) : device.toLatin1();
        // As the kernel: below whatever is seen there now.
        int parent = 1;
        qsizetype longest = -1;
        for (auto it = places.cbegin(); it != places.cend(); ++it) {
            const auto &place = it.value();
            const bool above = place == where || place == "/" || where.startsWith(place + '/');
            if (above && place.size() >= longest) {
                longest = place.size();
                parent = it.key();
            }
        }
        places[++mountId] = where;
        mountinfo += QByteArray::number(mountId) + ' ' + QByteArray::number(parent) + ' ' + number + ' ' + root + ' ' + where + " rw shared:1 - " + type
            + ' ' + source + " rw\n";
        write(u"proc/self/mountinfo"_s, mountinfo);
        return mountId;
    }

    void root() { mount(u"0:2"_s, "/", "tmpfs", "t"); }

    void sata(const QString &name, const QString &slot)
    {
        disk(name, {u"pci0000:00"_s, u"pci@"_s + slot});
        number(canonical(u"sys/block/"_s + name));
    }

    DiskInventory list() const { return *listDisks(paths); }
    QList<DiskFilesystem> filesystems(const DiskSources &sources = {}) const
    {
        return diskFilesystems(*readDiskMounts(paths), list(), paths, sources);
    }
    // "/home=sda,sdb"
    QStringList summary(const DiskSources &sources = {}) const
    {
        const auto inventory = list();
        QStringList result;
        for (const auto &filesystem : filesystems(sources)) {
            QStringList disks;
            for (const auto &id : filesystem.disks)
                disks << QString::fromLatin1(std::ranges::find(inventory.disks, id, &Disk::id)->kernelName);
            disks.sort();
            result << QString::fromUtf8(filesystem.mount.path) + u'=' + disks.join(u',')
                    + (filesystem.complete ? u""_s : u" incomplete"_s) + (filesystem.moreDisks ? u" more"_s : u""_s);
        }
        return result;
    }
    QHash<QString, int> numbers;
};

DiskCounters counters(std::chrono::nanoseconds at, quint64 reads = 0, quint64 readSectors = 0, quint32 readMs = 0,
                      quint64 writes = 0, quint64 writtenSectors = 0, quint32 writeMs = 0, quint32 busyMs = 0,
                      DiskId id = {1, 1})
{
    return {id, reads, readSectors, writes, writtenSectors, readMs, writeMs, busyMs, at};
}
}

// Called with the path of every read that gave something, before the caller
// gets it. So a test can hold the scan thread between any two steps.
std::mutex readHookMutex;
std::shared_ptr<std::function<void(const QByteArray &)>> readHook;
std::atomic<bool> hooked = false;
std::atomic<int> spaceCalls = 0, clockCalls = 0, steps = 0;
std::atomic<int> later = 0; // Seconds added to the time since the start.
std::atomic<int> laterMs = 0; // And milliseconds.

void setReadHook(std::function<void(const QByteArray &)> hook)
{
    const std::scoped_lock lock(readHookMutex);
    hooked = bool(hook);
    readHook = hook ? std::make_shared<std::function<void(const QByteArray &)>>(std::move(hook)) : nullptr;
}

void afterRead(int fd)
{
    if (!hooked)
        return;
    char path[4096];
    const auto size = ::readlink(("/proc/self/fd/" + QByteArray::number(fd)).constData(), path, sizeof(path));
    std::shared_ptr<std::function<void(const QByteArray &)>> hook;
    {
        const std::scoped_lock lock(readHookMutex);
        hook = readHook;
    }
    if (hook && size > 0)
        (*hook)(QByteArray(path, size));
}

extern "C" {
ssize_t __real_pread(int fd, void *buffer, size_t size, off_t offset);
ssize_t __real_pread64(int fd, void *buffer, size_t size, off64_t offset);
ssize_t __wrap_pread(int fd, void *buffer, size_t size, off_t offset)
{
    if (gone(fd)) {
        errno = ENODEV;
        return -1;
    }
    const auto result = __real_pread(fd, buffer, size, offset);
    afterRead(fd);
    return result;
}
ssize_t __wrap_pread64(int fd, void *buffer, size_t size, off64_t offset)
{
    if (gone(fd)) {
        errno = ENODEV;
        return -1;
    }
    const auto result = __real_pread64(fd, buffer, size, offset);
    afterRead(fd);
    return result;
}
int __real_openat(int directory, const char *path, int flags, ...);
int __wrap_openat(int directory, const char *path, int flags, ...)
{
    steps += (flags & O_PATH) != 0;
    return __real_openat(directory, path, flags); // Nobody here creates files with it.
}
ssize_t __real_read(int fd, void *buffer, size_t size);
ssize_t __wrap_read(int fd, void *buffer, size_t size)
{
    const auto result = __real_read(fd, buffer, size);
    if (result > 0)
        afterRead(fd);
    return result;
}
int __real_fstatvfs(int fd, struct statvfs *info);
int __wrap_fstatvfs(int fd, struct statvfs *info)
{
    ++spaceCalls;
    return __real_fstatvfs(fd, info);
}
int __real_clock_gettime(clockid_t clock, timespec *time);
int __wrap_clock_gettime(clockid_t clock, timespec *time)
{
    const int result = __real_clock_gettime(clock, time);
    if (clock == CLOCK_BOOTTIME) {
        const long nanoseconds = time->tv_nsec + (laterMs % 1000) * 1000000L;
        time->tv_sec += later + laterMs / 1000 + nanoseconds / 1000000000;
        time->tv_nsec = nanoseconds % 1000000000;
        ++clockCalls;
    }
    return result;
}
}

class DiskDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void cleanup()
    {
        unplugged = 0;
        later = laterMs = 0;
        setReadHook({});
    }
    void localDisks();
    void remoteDisks();
    void multipath();
    void ignored();
    void order();
    void cap();
    void types();
    void motors_data();
    void motors();
    void motorHidden();
    void models();
    void shortModels_data();
    void shortModels();
    void failedList();
    void uncertainList_data();
    void uncertainList();
    void uncertainNew();
    void uncertainMultipath();
    void outageIsGap();
    void queueValues();
    void stat_data();
    void stat();
    void statOverflow();
    void rates();
    void wraps();
    void busyLimit();
    void responses();
    void collector();
    void unplug();
    void waitSurvivesNeighbours();
    void sameNameAgain();
    void mediaChange();
    void uncertainMedia();
    void series();
    void seriesGaps();
    void quickReset();
    void countingOff();
    void countingUnverified();
    void quietWork();
    void sameInstant();
    void selection();
    void systemDiskLate();
    void storeSample();
    void mountInfo();
    void mountedPartitions();
    void stackedDevices();
    void btrfs();
    void bindMounts();
    void coveredBindMount();
    void unplacedPools_data();
    void unplacedPools();
    void poolNames();
    void poolLists();
    void zfsPools();
    void zfsSystemDisk();
    void zfsLooks();
    void zfsReplaced_data();
    void zfsReplaced();
    void zfsPoolAge();
    void zfsManyDatasets();
    void zfsSpace_data();
    void zfsSpace();
    void zfsSpaceChanges();
    void zfsState();
    void zfsSpaceStops();
    void zfsPauseEnds_data();
    void zfsPauseEnds();
    void zfsLooksWhenAwake();
    void bcachefsMembers_data();
    void bcachefsMembers();
    void diskTools();
    void diskToolsEnd();
    void looksSlow();
    void looksChecks_data();
    void looksChecks();
    void looksOverdue_data();
    void looksOverdue();
    void diskToolsWithoutThreads();
    void ntfs3g_data();
    void ntfs3g();
    void unplugWithoutSequence();
    void limitsFail();
    void heatLimitFails();
    void neverAsked_data();
    void neverAsked();
    void hiddenMounts();
    void systemDisks();
    void mountNames_data();
    void mountNames();
    void awake();
    void awakeMultipath();
    void thermometer();
    void thermometerRules();
    void realSpace();
    void scannerRestarts_data();
    void scannerRestarts();
    void scannerStops();
    void looks();
    void looksOnlyAsked();
    void looksLate_data();
    void looksLate();
    void looksBetween();
    void looksLateCheck_data();
    void looksLateCheck();
    void looksOldList();
    void spaceLosesDisk();
    void looksRemounted();
    void looksUnwatched_data();
    void looksUnwatched();
    void stopsEverywhere_data();
    void stopsEverywhere();
    void changesOnTheWay_data();
    void changesOnTheWay();
    void looksCovered();
    void heatDue();
    void heatRejected_data();
    void heatRejected();
    void heatOld();
    void heat();
    void heatLateType();
    void heatHangs();
    void heatSwapped();
    void looksOtherDisk();
    void looksWhenAwake();
    void looksStick();
    void looksStop();
    void lookStuck();
    void exactPercent();
    void detailsExpire();
    void scannerPublishes();
    void detachedThreads();
    void scannerCounted();
    void scannerStuck();
    void scannerStuckNeighbour();
    void scannerRetries();
    void scannerStuckType();
    void scannerClosedWhileListing();
};

void DiskDataTest::localDisks()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:00:17.0"_s, u"ata6"_s, u"host5"_s, u"target5:0:0"_s, u"scsi@5:0:0:0"_s});
    f.disk(u"sdb"_s, {u"pci0000:00"_s, u"pci@0000:00:14.0"_s, u"usb@usb1"_s, u"usb@1-2"_s, u"usb@1-2:1.0"_s, u"host6"_s, u"scsi@6:0:0:0"_s});
    f.disk(u"vda"_s, {u"pci0000:00"_s, u"pci@0000:00:04.0"_s, u"virtio@virtio2"_s});
    f.disk(u"xvda"_s, {u"xen@vbd-768"_s});
    f.disk(u"mmcblk0"_s, {u"platform@soc"_s, u"mmc_host"_s, u"mmc@mmc0:0001"_s});
    const auto inventory = listDisks(f.paths);
    QVERIFY(inventory);
    QCOMPARE(inventory->disks.size(), 6);
    for (const auto &disk : inventory->disks) {
        QCOMPARE(disk.bytes, 2000ULL * 512);
        QVERIFY(disk.id.node && disk.id.sequence);
        QCOMPARE(disk.removable, disk.kernelName == "sdb");
        QVERIFY(!disk.multipath && !disk.counting && disk.available && !disk.exchangeableMedia);
    }
}

void DiskDataTest::remoteDisks()
{
    Fixture f;
    // Software iSCSI hangs off the platform bus, offloaded iSCSI off PCI.
    f.disk(u"sda"_s, {u"platform@platform"_s, u"host7"_s, u"session1"_s, u"target7:0:0"_s, u"scsi@7:0:0:0"_s});
    f.disk(u"sdb"_s, {u"pci0000:00"_s, u"pci@0000:02:00.0"_s, u"host8"_s, u"session12"_s, u"target8:0:0"_s, u"scsi@8:0:0:0"_s});
    f.disk(u"sdc"_s, {u"pci0000:00"_s, u"pci@0000:03:00.0"_s, u"host9"_s, u"rport-9:0-1"_s, u"target9:0:0"_s, u"scsi@9:0:0:0"_s});
    f.disk(u"rbd0"_s, {u"rbd"_s, u"rbd@0"_s});
    // ib_srp: the port is a neighbour of the target, not above it.
    f.disk(u"sde"_s, {u"pci0000:00"_s, u"pci@0000:04:00.0"_s, u"host11"_s, u"target11:0:0"_s, u"scsi@11:0:0:0"_s});
    f.device({u"pci0000:00"_s, u"0000:04:00.0"_s, u"host11"_s, u"port-11:1"_s});
    f.device({u"pci0000:00"_s, u"0000:04:00.0"_s, u"host11"_s, u"srp_host"_s, u"host11"_s});
    f.disk(u"sdd"_s, {u"pseudo_0"_s, u"pseudo@adapter0"_s, u"host10"_s, u"scsi@10:0:0:0"_s});
    f.nvme(u"nvme5n1"_s, u"0000:05:00.0"_s, u"nvme5"_s, "tcp");
    f.nvme(u"nvme6n1"_s, u"0000:06:00.0"_s, u"nvme6"_s, "rdma");
    f.nvme(u"nvme7n1"_s, u"0000:07:00.0"_s, u"nvme7"_s, "");
    f.disk(u"nvme8n1"_s, {u"pci0000:00"_s, u"pci@0000:08:00.0"_s, u"nvme"_s, u"nvme8"_s}); // No transport.
    QCOMPARE(f.names(), QByteArrayList());
    f.nvme(u"nvme9n1"_s, u"0000:09:00.0"_s, u"nvme9"_s, "apple-nvme");
    QCOMPARE(f.names(), QByteArrayList{"nvme9n1"});
    // SAS has ports above its disks, and is local.
    f.disk(u"sdf"_s, {u"pci0000:00"_s, u"pci@0000:0a:00.0"_s, u"host12"_s, u"port-12:0"_s, u"end_device-12:0"_s, u"target12:0:0"_s, u"scsi@12:0:0:0"_s});
    QCOMPARE(f.names(), (QByteArrayList{"nvme9n1", "sdf"}));
}

void DiskDataTest::multipath()
{
    Fixture f;
    f.nvme(u"nvme0c0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme0c1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    f.set(u"nvme0c0n1"_s, u"hidden"_s, "1\n");
    f.set(u"nvme0c1n1"_s, u"hidden"_s, "1\n");
    f.disk(u"nvme0n1"_s, {u"virtual"_s, u"nvme-subsystem"_s, u"nvme-subsys0"_s});
    const auto subsystem = f.path(u"sys/devices/virtual/nvme-subsystem/nvme-subsys0"_s);
    QCOMPARE(f.names(), QByteArrayList()); // No controller proves anything yet.
    const auto controller = [&](const QString &pci, const QString &name) {
        return f.path(u"sys/devices/pci0000:00/"_s + pci + u"/nvme/"_s + name);
    };
    QVERIFY(QFile::link(controller(u"0000:01:00.0"_s, u"nvme0"_s), subsystem + u"/nvme0"_s));
    QVERIFY(QFile::link(controller(u"0000:02:00.0"_s, u"nvme1"_s), subsystem + u"/nvme1"_s));
    const auto inventory = listDisks(f.paths);
    QVERIFY(inventory);
    QCOMPARE(inventory->disks.size(), 1);
    QVERIFY(inventory->disks.front().multipath);
    QCOMPARE(inventory->disks.front().type, DiskType::Nvme);
    // One network path is enough to make it a network disk.
    f.write(u"sys/devices/pci0000:00/0000:02:00.0/nvme/nvme1/transport"_s, "tcp\n");
    QCOMPARE(f.names(), QByteArrayList());
}

void DiskDataTest::ignored()
{
    Fixture f;
    const QStringList pci{u"pci0000:00"_s, u"pci@0000:01:00.0"_s};
    f.disk(u"loop0"_s, {u"virtual"_s}, false);
    f.disk(u"dm-0"_s, {u"virtual"_s}, false);
    f.disk(u"zram0"_s, {u"virtual"_s}, false);
    f.disk(u"sr0"_s, pci);
    f.disk(u"fd0"_s, pci);
    f.disk(u"mmcblk0boot0"_s, {u"platform@soc"_s, u"mmc@mmc0:0001"_s});
    f.disk(u"mmcblk0rpmb"_s, {u"platform@soc"_s, u"mmc@mmc0:0002"_s});
    f.disk(u"sda"_s, pci);
    f.set(u"sda"_s, u"size"_s, "0\n"); // Card reader without a card.
    f.disk(u"sdb"_s, pci);
    f.set(u"sdb"_s, u"size"_s, "many\n");
    f.disk(u"sdc"_s, pci);
    f.set(u"sdc"_s, u"size"_s, "18446744073709551615\n");
    f.disk(u"sdd"_s, pci);
    f.set(u"sdd"_s, u"diskseq"_s, "x\n");
    QCOMPARE(f.names(), QByteArrayList());
    f.disk(u"sde"_s, pci);
    // Before Linux 5.15 and without multipath support.
    QVERIFY(QFile::remove(f.path(u"sys/block/sde/diskseq"_s)));
    QVERIFY(QFile::remove(f.path(u"sys/block/sde/hidden"_s)));
    const auto inventory = listDisks(f.paths);
    QCOMPARE(inventory->disks.size(), 1);
    QCOMPARE(inventory->disks.front().id.sequence, 0ULL);
    f.set(u"sda"_s, u"size"_s, "64\n");
    QCOMPARE(f.names().size(), 2);
}

void DiskDataTest::order()
{
    Fixture f;
    const auto ata = [](const QString &port) {
        return QStringList{u"pci0000:00"_s, u"pci@0000:00:17.0"_s, port, u"host5"_s, u"scsi@5:0:0:0"_s};
    };
    const auto usb = [](const QString &port) {
        return QStringList{u"pci0000:00"_s, u"pci@0000:00:14.0"_s, u"usb@usb1"_s, u"usb@"_s + port, u"scsi@6:0:0:0"_s};
    };
    f.disk(u"sdz"_s, usb(u"1-9"_s));
    f.disk(u"sda"_s, ata(u"ata10"_s));
    f.disk(u"sdc"_s, ata(u"ata9"_s));
    f.nvme(u"nvme0n1"_s, u"0000:82:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme1n1"_s, u"0000:0a:00.0"_s, u"nvme1"_s);
    QCOMPARE(f.names(), (QByteArrayList{"sdc", "sda", "nvme1n1", "nvme0n1", "sdz"}));
    // A stick in an earlier port still gets the last place.
    f.disk(u"sdb"_s, usb(u"1-1"_s));
    QCOMPARE(f.names(), (QByteArrayList{"sdc", "sda", "nvme1n1", "nvme0n1", "sdz", "sdb"}));
    // Before Linux 5.15 the inode number stands in.
    QVERIFY(QFile::remove(f.path(u"sys/block/sdz/diskseq"_s)) && QFile::remove(f.path(u"sys/block/sdb/diskseq"_s)));
    const auto disks = listDisks(f.paths)->disks;
    QVERIFY(disks[4].id.node < disks[5].id.node);
}

void DiskDataTest::cap()
{
    Fixture f;
    for (int i = 0; i < 35; ++i)
        f.nvme(u"nvme%1n1"_s.arg(34 - i), u"0000:%1:00.0"_s.arg(i, 2, 16, u'0'), u"nvme%1"_s.arg(34 - i));
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"usb@usb1"_s});
    const auto inventory = listDisks(f.paths);
    QCOMPARE(inventory->disks.size(), DiskInventory::MaxDisks);
    QCOMPARE(inventory->omitted, 4);
    QCOMPARE(inventory->disks.front().kernelName, "nvme34n1");
    QCOMPARE(inventory->disks.back().kernelName, "nvme3n1");
}

void DiskDataTest::types()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.disk(u"mmcblk0"_s, {u"platform@soc"_s, u"mmc@mmc0:0001"_s});
    f.write(u"sys/block/mmcblk0/device/type"_s, "SD\n");
    f.disk(u"mmcblk1"_s, {u"platform@soc"_s, u"mmc@mmc1:0001"_s});
    f.write(u"sys/block/mmcblk1/device/type"_s, "MMC\n");
    f.disk(u"mmcblk2"_s, {u"platform@soc"_s, u"mmc@mmc2:0001"_s});
    f.write(u"sys/block/mmcblk2/device/type"_s, "SDIO\n");
    f.disk(u"vda"_s, {u"pci0000:00"_s, u"pci@0000:04:00.0"_s, u"virtio@virtio0"_s});
    f.set(u"vda"_s, u"queue/rotational"_s, "1\n");
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:05:00.0"_s});
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.disk(u"sdb"_s, {u"pci0000:00"_s, u"pci@0000:06:00.0"_s});
    f.disk(u"sdc"_s, {u"pci0000:00"_s, u"pci@0000:07:00.0"_s});
    f.set(u"sdc"_s, u"queue/rotational"_s, "?\n");
    f.disk(u"sdd"_s, {u"pci0000:00"_s, u"pci@0000:08:00.0"_s, u"usb@1-1"_s});
    f.set(u"sdd"_s, u"queue/rotational"_s, "1\n");
    auto inventory = listDisks(f.paths);
    QCOMPARE(inventory->disks.size(), 9);
    std::map<QByteArray, DiskType> before, after;
    for (auto &disk : inventory->disks) {
        before[disk.kernelName] = disk.type;
        QCOMPARE(readDiskType(disk, f.paths), disk.kernelName != "sdc");
        after[disk.kernelName] = disk.type;
        QCOMPARE(disk.removable, disk.kernelName == "mmcblk0" || disk.kernelName == "sdd");
    }
    QCOMPARE(before["sda"], DiskType::Unknown);
    QCOMPARE(after["nvme0n1"], DiskType::Nvme);
    QCOMPARE(after["mmcblk0"], DiskType::SdCard);
    QCOMPARE(after["mmcblk1"], DiskType::Emmc);
    QCOMPARE(after["mmcblk2"], DiskType::Unknown);
    QCOMPARE(after["vda"], DiskType::Virtual);
    QCOMPARE(after["sda"], DiskType::HardDisk);
    QCOMPARE(after["sdb"], DiskType::Ssd);
    QCOMPARE(after["sdc"], DiskType::Unknown);
    QCOMPARE(after["sdd"], DiskType::Usb);
}

// Only a disk with a motor has to be left asleep.
void DiskDataTest::motors_data()
{
    using Motor = std::optional<bool>;
    QTest::addColumn<QString>("name");
    QTest::addColumn<QStringList>("place");
    QTest::addColumn<QByteArray>("rotational");
    QTest::addColumn<QByteArray>("removable");
    QTest::addColumn<Motor>("listed"); // Before anything is read that can wait.
    QTest::addColumn<Motor>("motor");
    QTest::addColumn<QByteArray>("page"); // vpd_pgb1. Empty: not there.
    const QStringList pci{u"pci0000:00"_s, u"pci@0000:05:00.0"_s}, usb = pci + QStringList{u"usb@1-1"_s}, mmc{u"platform@soc"_s, u"mmc@mmc0:0001"_s};
    const auto row = [](const char *title, const QString &name, const QStringList &place, const char *rotational, const char *removable, Motor listed, Motor motor, int rate = -1, int length = 64) {
        QByteArray page("\x00\xb1\x00\x3c", 4);
        page += char(rate >> 8);
        page += char(rate & 0xff);
        QTest::newRow(title) << name << place << QByteArray(rotational) << QByteArray(removable) << listed << motor
                             << (rate < 0 ? QByteArray() : page.leftJustified(64, '\0').first(length));
    };
    row("hard disk", u"sda"_s, pci, "1", "0", {}, true);
    row("ssd", u"sda"_s, pci, "0", "0", {}, false);
    row("neither", u"sda"_s, pci, "?", "0", {}, {});
    row("stick that claims to turn", u"sda"_s, usb, "1", "1", false, false);
    row("honest stick", u"sda"_s, usb, "0", "1", false, false);
    // A hard disk in a cartridge says how fast it turns (#524).
    row("cartridge", u"sda"_s, usb, "1", "1", true, true, 7200);
    row("cartridge, slowest", u"sda"_s, usb, "1", "1", true, true, 0x401);
    row("stick with a page", u"sda"_s, usb, "1", "1", false, false, 0);
    row("stick, reserved", u"sda"_s, usb, "1", "1", false, false, 0x400);
    row("stick, reserved too", u"sda"_s, usb, "1", "1", false, false, 0xffff);
    row("stick that says it doesn't", u"sda"_s, usb, "0", "1", false, false, 1);
    row("stick with half a page", u"sda"_s, usb, "1", "1", false, false, 7200, 5);
    row("usb hard disk", u"sda"_s, usb, "1", "0", {}, true);
    row("usb hard disk with a page", u"sda"_s, usb, "1", "0", {}, true, 5400);
    row("usb ssd", u"sda"_s, usb, "0", "0", {}, false);
    row("usb, no answer", u"sda"_s, usb, "?", "0", {}, {});
    row("removable, not usb", u"sda"_s, pci, "1", "1", {}, true);
    row("sd card", u"mmcblk0"_s, mmc, "1", "0", false, false);
    row("virtual", u"vda"_s, pci + QStringList{u"virtio@virtio0"_s}, "0", "0", {}, {});
}

void DiskDataTest::motors()
{
    using Motor = std::optional<bool>;
    QFETCH(QString, name);
    QFETCH(QStringList, place);
    QFETCH(QByteArray, rotational);
    QFETCH(QByteArray, removable);
    QFETCH(Motor, listed);
    QFETCH(Motor, motor);
    QFETCH(QByteArray, page);
    Fixture f;
    f.disk(name, place);
    f.set(name, u"queue/rotational"_s, rotational + '\n');
    f.set(name, u"removable"_s, removable + '\n');
    if (!page.isEmpty())
        f.set(name, u"device/vpd_pgb1"_s, page);
    int reads = 0;
    DiskSources sources;
    sources.queue = [&](const QByteArray &, const char *file) -> std::optional<QByteArray> {
        reads += qstrcmp(file, "rotational") == 0;
        return rotational;
    };
    auto inventory = listDisks(f.paths, sources);
    QCOMPARE(inventory->disks.size(), 1);
    QCOMPARE(inventory->disks.front().motor, listed);
    const bool known = readDiskType(inventory->disks.front(), f.paths, sources);
    QCOMPARE(inventory->disks.front().motor, motor);
    QCOMPARE(known, motor.has_value() || name == u"vda"_s);
    // The next list still knows it and doesn't ask again.
    const int before = reads;
    auto next = listDisks(f.paths, sources, &*inventory);
    QCOMPARE(next->disks.front().motor, motor);
    readDiskType(next->disks.front(), f.paths, sources);
    QCOMPARE(reads - before, int(rotational == "?"));
}

// The page is there and can't be read: in doubt it has a motor.
void DiskDataTest::motorHidden()
{
    if (::geteuid() == 0)
        QSKIP("Root can read everything.");
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:05:00.0"_s, u"usb@1-1"_s});
    f.set(u"sda"_s, u"removable"_s, "1\n");
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.set(u"sda"_s, u"device/vpd_pgb1"_s, "x");
    QVERIFY(QFile::setPermissions(f.path(u"sys/block/sda/device/vpd_pgb1"_s), {}));
    auto inventory = listDisks(f.paths);
    QVERIFY(!inventory->disks.front().motor);
    QVERIFY(readDiskType(inventory->disks.front(), f.paths));
    QCOMPARE(inventory->disks.front().motor, true);
}

void DiskDataTest::models()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.write(u"sys/block/nvme0n1/device/model"_s, "WD_BLACK SN850X 4000GB                  \n");
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:02:00.0"_s});
    f.write(u"sys/block/sda/device/vendor"_s, "ATA     \n");
    f.write(u"sys/block/sda/device/model"_s, "Samsung SSD 860 \n");
    f.disk(u"sdb"_s, {u"pci0000:00"_s, u"pci@0000:03:00.0"_s});
    f.write(u"sys/block/sdb/device/vendor"_s, "SanDisk \n");
    f.write(u"sys/block/sdb/device/model"_s, "Cruzer <b>Blade</b>\n");
    f.disk(u"sdc"_s, {u"pci0000:00"_s, u"pci@0000:04:00.0"_s});
    auto inventory = listDisks(f.paths);
    QCOMPARE(inventory->disks.size(), 4);
    QCOMPARE(inventory->disks[0].model, u"WD_BLACK SN850X 4000GB"_s);
    QCOMPARE(inventory->disks[1].model, u"Samsung SSD 860"_s);
    QCOMPARE(inventory->disks[2].model, u"SanDisk Cruzer <b>Blade</b>"_s);
    QCOMPARE(inventory->disks[3].model, QString());
    DiskSources sources;
    sources.model = [](const QString &path) { return path.endsWith(u"sda"_s) ? u" Samsung SSD 860 EVO 2TB  "_s : QString(); };
    QCOMPARE(listDisks(f.paths, sources)->disks[1].model, u"Samsung SSD 860 EVO 2TB"_s);
}

void DiskDataTest::shortModels_data()
{
    QTest::addColumn<QString>("model");
    QTest::addColumn<QString>("expected");
    const auto row = [](const char *model, const char *expected) {
        QTest::newRow(model) << QString::fromLatin1(model) << QString::fromLatin1(expected);
    };
    row("WD_BLACK SN850X 4000GB", "WD Black SN850X 4TB");
    row("Samsung SSD 990 PRO with Heatsink 4TB", "Samsung 990 PRO 4TB");
    row("Samsung SSD 860 EVO 2TB", "Samsung 860 EVO 2TB");
    row("Disk 1500GB", "Disk 1500GB");
    row("Disk A4000GB", "Disk A4000GB");
    row("Disk 4000GBX", "Disk 4000GBX");
    row("Disk 12000GB", "Disk 12TB");
    row("", "");
}

void DiskDataTest::shortModels()
{
    QFETCH(QString, model);
    QTEST(shortDiskModel(model), "expected");
}

void DiskDataTest::failedList()
{
    Fixture f;
    const auto empty = listDisks(f.paths);
    QVERIFY(empty && empty->disks.isEmpty());
    QVERIFY(QDir(f.path(u"sys/block"_s)).removeRecursively());
    QVERIFY(!listDisks(f.paths)); // Not the same as an empty list.
}

void DiskDataTest::uncertainList_data()
{
    QTest::addColumn<QString>("field");
    for (const auto *field : {"", "hidden", "diskseq", "size"})
        QTest::newRow(field[0] ? field : "folder") << QString::fromLatin1(field);
}

// A disk that can't be read for a moment is neither gone nor new.
void DiskDataTest::uncertainList()
{
    if (::geteuid() == 0)
        QSKIP("Root can read everything.");
    QFETCH(QString, field);
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    auto before = *listDisks(f.paths);
    before.disks[0].counting = true;
    DiskStore store;
    store.setInventory(before);
    const auto path = QFileInfo(f.path(u"sys/block/nvme0n1/"_s + field)).canonicalFilePath();
    const auto permissions = QFile::permissions(path);
    QVERIFY(QFile::setPermissions(path, {}));
    bool complete = true;
    const auto during = listDisks(f.paths, {}, &before, &complete);
    QVERIFY(QFile::setPermissions(path, permissions));
    QVERIFY(during && !complete);
    auto kept = before;
    kept.disks[0].available = false;
    QCOMPARE(*during, kept);
    const auto after = listDisks(f.paths, {}, &*during, &complete);
    QVERIFY(complete);
    QCOMPARE(*after, before); // Also keeps what queue/ said.
    f.remove(u"nvme0n1"_s);
    QCOMPARE(listDisks(f.paths, {}, &before, &complete)->disks.size(), 1);
    QVERIFY(complete); // Really gone.
}

void DiskDataTest::uncertainNew()
{
    if (::geteuid() == 0)
        QSKIP("Root can read everything.");
    const DiskInventory none;
    bool complete = true;
    Fixture hidden;
    hidden.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    hidden.set(u"nvme0n1"_s, u"hidden"_s, "1\n");
    QVERIFY(listDisks(hidden.paths, {}, &none, &complete)->disks.isEmpty() && complete);
    QVERIFY(QFile::setPermissions(hidden.path(u"sys/block/nvme0n1/hidden"_s), {}));
    QVERIFY(listDisks(hidden.paths, {}, &none, &complete)->disks.isEmpty() && !complete);
    Fixture remote;
    remote.nvme(u"nvme1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s, "tcp");
    QVERIFY(listDisks(remote.paths, {}, &none, &complete)->disks.isEmpty() && complete);
    QVERIFY(QFile::setPermissions(remote.path(u"sys/block/nvme1n1/device/transport"_s), {}));
    QVERIFY(listDisks(remote.paths, {}, &none, &complete)->disks.isEmpty() && !complete);
}

void DiskDataTest::uncertainMultipath()
{
    if (::geteuid() == 0)
        QSKIP("Root can read everything.");
    Fixture f;
    f.nvme(u"nvme0c0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.set(u"nvme0c0n1"_s, u"hidden"_s, "1\n");
    f.disk(u"nvme0n1"_s, {u"virtual"_s, u"nvme-subsystem"_s, u"nvme-subsys0"_s});
    const auto subsystem = f.path(u"sys/devices/virtual/nvme-subsystem/nvme-subsys0"_s);
    QVERIFY(QFile::link(f.path(u"sys/devices/pci0000:00/0000:01:00.0/nvme/nvme0"_s), subsystem + u"/nvme0"_s));
    const auto before = *listDisks(f.paths);
    QCOMPARE(before.disks.size(), 1);
    // Can be entered but not listed.
    const auto folder = QFile::encodeName(subsystem);
    QCOMPARE(::chmod(folder.constData(), 0111), 0);
    bool complete = true;
    const auto during = listDisks(f.paths, {}, &before, &complete);
    QCOMPARE(::chmod(folder.constData(), 0755), 0);
    QVERIFY(!complete);
    QCOMPARE(during->disks.size(), 1);
    QVERIFY(!during->disks.front().available);
    // Listed and without controllers is an answer.
    QVERIFY(QFile::remove(subsystem + u"/nvme0"_s));
    QVERIFY(listDisks(f.paths, {}, &before, &complete)->disks.isEmpty() && complete);
}

// The counters keep working while the list says the disk can't be confirmed.
void DiskDataTest::outageIsGap()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    DiskCollector collector(f.paths, f.clock());
    DiskStore store;
    std::vector<DiskReading> readings;
    std::optional<DiskInventory> list;
    const auto scan = [&] {
        list = listDisks(f.paths, {}, list ? &*list : nullptr);
        for (auto &disk : list->disks)
            readDiskCounting(disk, f.paths);
        collector.setDisks(*list);
        store.setInventory(*list);
    };
    const auto sample = [&](std::chrono::seconds at) {
        f.now = at;
        collector.readCounters(readings);
        store.applySample(readings, 2000ms, false, false, 0);
    };
    scan();
    const auto first = list->disks[0].id, second = list->disks[1].id;
    QCOMPARE(store.selected()->id, first);
    for (const auto at : {10s, 12s, 14s})
        sample(at);
    f.set(u"nvme0n1"_s, u"size"_s, "?\n");
    scan();
    QVERIFY(!store.series(first)->rates && store.series(second)->rates);
    f.set(u"nvme0n1"_s, u"size"_s, "2000\n");
    scan(); // Fine again before the next reading.
    sample(16s);
    QVERIFY(!store.series(first)->rates);
    sample(18s);
    QCOMPARE(store.series(first)->history.size(), 3);
    QVERIFY(store.series(first)->history.last().breakBefore);
    QCOMPARE(store.series(second)->history.size(), 4);
    QVERIFY(!store.series(second)->history.last().breakBefore);
    QCOMPARE(store.selected()->id, first);
    f.set(u"nvme0n1"_s, u"size"_s, "?\n");
    scan();
    sample(20s);
    sample(22s);
    QCOMPARE(store.series(first)->history.size(), 3); // Nothing while it lasts.
}

void DiskDataTest::queueValues()
{
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:02:00.0"_s});
    auto disk = listDisks(f.paths)->disks.front();
    QVERIFY(readDiskCounting(disk, f.paths));
    QCOMPARE(disk.counting, true);
    for (const auto &text : {"0\n", "", "2\n", "yes\n"}) {
        f.set(u"sda"_s, u"queue/iostats"_s, text);
        QCOMPARE(readDiskCounting(disk, f.paths), QByteArrayView(text) == "0\n");
        QCOMPARE(disk.counting, false);
    }
    f.set(u"sda"_s, u"queue/iostats"_s, "1\n");
    QVERIFY(readDiskCounting(disk, f.paths));
    QCOMPARE(disk.counting, true);
    QVERIFY(QFile::remove(f.path(u"sys/block/sda/queue/iostats"_s)));
    QVERIFY(!readDiskCounting(disk, f.paths));
    QCOMPARE(disk.counting, false);
    // Another disk took the name: its values mustn't land here.
    f.set(u"sda"_s, u"queue/iostats"_s, "1\n");
    f.set(u"sda"_s, u"diskseq"_s, "77\n");
    QVERIFY(!readDiskCounting(disk, f.paths));
    QCOMPARE(disk.counting, false);
    // Swapped while the read was waiting: the answer may belong to either one.
    disk = listDisks(f.paths)->disks.front();
    DiskSources swap;
    swap.queue = [&](const QByteArray &, const char *) {
        f.set(u"sda"_s, u"diskseq"_s, "78\n");
        return std::optional<QByteArray>("1");
    };
    QVERIFY(!readDiskCounting(disk, f.paths, swap));
    QCOMPARE(disk.counting, std::nullopt);
    // The type is settled once and then left alone.
    disk = listDisks(f.paths)->disks.front();
    int reads = 0;
    DiskSources sources;
    sources.queue = [&](const QByteArray &, const char *) { ++reads; return std::optional<QByteArray>("1"); };
    QVERIFY(readDiskType(disk, f.paths, sources) && readDiskType(disk, f.paths, sources));
    QCOMPARE(disk.type, DiskType::HardDisk);
    QCOMPARE(reads, 1);
}

void DiskDataTest::stat_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<bool>("valid");
    QTest::newRow("11 fields") << statLine(1, 2, 3, 4, 5, 6, 7, "") << true;
    QTest::newRow("15 fields") << statLine(1, 2, 3, 4, 5, 6, 7, " 1 1 1 1") << true;
    QTest::newRow("17 fields") << statLine(1, 2, 3, 4, 5, 6, 7) << true;
    QTest::newRow("no spaces first") << QByteArray("1 0 2 3 4 0 5 6 0 7 9\n") << true;
    QTest::newRow("10 fields") << QByteArray("1 0 2 3 4 0 5 6 0 7\n") << false;
    QTest::newRow("cut off") << QByteArray("1 0 2 3 4 0 5 6 0 7 9") << false;
    QTest::newRow("empty") << QByteArray() << false;
    QTest::newRow("word") << QByteArray("1 0 2 x 4 0 5 6 0 7 9\n") << false;
    QTest::newRow("glued") << QByteArray("1 0 2x 3 4 0 5 6 0 7 9\n") << false;
    QTest::newRow("negative") << QByteArray("1 0 2 -3 4 0 5 6 0 7 9\n") << false;
    QTest::newRow("19 fields") << statLine(1, 2, 3, 4, 5, 6, 7, " 1 1 1 1 1 1 1 9999999999") << true;
    QTest::newRow("junk after") << statLine(1, 2, 3, 4, 5, 6, 7, " x") << false;
    QTest::newRow("long after") << statLine(1, 2, 3, 4, 5, 6, 7, " 99999999999999999999999") << false;
    QTest::newRow("two lines") << statLine(1, 2, 3, 4, 5, 6, 7) + statLine(1, 2, 3, 4, 5, 6, 7) << false;
    QTest::newRow("field 9") << QByteArray("1 0 2 3 4 0 5 6 4294967296 7 9\n") << false;
    QTest::newRow("field 11") << QByteArray("1 0 2 3 4 0 5 6 0 7 4294967296\n") << false;
    QTest::newRow("field 15") << statLine(1, 2, 3, 4, 5, 6, 7, " 1 1 1 4294967296") << false;
    QTest::newRow("field 17") << statLine(1, 2, 3, 4, 5, 6, 7, " 1 1 1 1 1 4294967296") << false;
    QTest::newRow("too long") << QByteArray("1 0 99999999999999999999999 3 4 0 5 6 0 7 9\n") << false;
}

void DiskDataTest::stat()
{
    QFETCH(QByteArray, text);
    QFETCH(bool, valid);
    const auto parsed = parseDiskStat(text);
    QCOMPARE(parsed.has_value(), valid);
    if (!valid)
        return;
    QCOMPARE(parsed->reads, 1ULL);
    QCOMPARE(parsed->readSectors, 2ULL);
    QCOMPARE(parsed->readMs, 3U);
    QCOMPARE(parsed->writes, 4ULL);
    QCOMPARE(parsed->writtenSectors, 5ULL);
    QCOMPARE(parsed->writeMs, 6U);
    QCOMPARE(parsed->busyMs, 7U);
    QCOMPARE(parsed->readBytes(), 1024ULL);
    QCOMPARE(parsed->writtenBytes(), 2560ULL);
}

void DiskDataTest::statOverflow()
{
    constexpr quint64 most = std::numeric_limits<quint32>::max();
    QVERIFY(parseDiskStat(statLine(1, 2, most, 4, 5, most, most)));
    QVERIFY(!parseDiskStat(statLine(1, 2, most + 1, 4, 5, 6, 7)));
    QVERIFY(!parseDiskStat(statLine(1, 2, 3, 4, 5, most + 1, 7)));
    QVERIFY(!parseDiskStat(statLine(1, 2, 3, 4, 5, 6, most + 1)));
    constexpr quint64 sectors = std::numeric_limits<quint64>::max() / 512;
    QVERIFY(parseDiskStat(statLine(1, sectors, 3, 4, sectors, 6, 7)));
    QVERIFY(!parseDiskStat(statLine(1, sectors + 1, 3, 4, 5, 6, 7)));
    QVERIFY(!parseDiskStat(statLine(1, 2, 3, 4, sectors + 1, 6, 7)));
}

void DiskDataTest::rates()
{
    const auto before = counters(10s, 100, 1000, 50, 200, 2000, 60, 500);
    const auto after = counters(12s, 110, 1000 + 4096, 54, 210, 2000 + 8192, 64, 1500);
    const auto rates = diskRates(before, after);
    QVERIFY(rates);
    QCOMPARE(rates->readBytesPerSecond, 1024.0 * 1024);
    QCOMPARE(rates->writtenBytesPerSecond, 2048.0 * 1024);
    QCOMPARE(rates->activePercent, 50.0);
    QCOMPARE(rates->response, (DiskResponse{8 / 20.0, 20}));
    // A trim: busy all the time with nothing read or written.
    const auto trim = diskRates(before, counters(12s, 100, 1000, 50, 200, 2000, 60, 2500));
    QCOMPARE(trim->activePercent, 100.0);
    QCOMPARE(trim->readBytesPerSecond, 0.0);
    QVERIFY(!trim->response);
    QVERIFY(!diskRates(before, counters(10s, 100, 1000, 50, 200, 2000, 60, 500)));
    QVERIFY(!diskRates(before, counters(9s, 100, 1000, 50, 200, 2000, 60, 500)));
    QVERIFY(!diskRates(before, counters(12s, 99, 1000, 50, 200, 2000, 60, 500)));
    QVERIFY(!diskRates(before, counters(12s, 100, 999, 50, 200, 2000, 60, 500)));
    QVERIFY(!diskRates(before, counters(12s, 100, 1000, 50, 199, 2000, 60, 500)));
    QVERIFY(!diskRates(before, counters(12s, 100, 1000, 50, 200, 1999, 60, 500)));
    QVERIFY(!diskRates(before, counters(12s, 100, 1000, 50, 200, 2000, 60, 500, {1, 2})));
}

void DiskDataTest::wraps()
{
    constexpr quint32 most = std::numeric_limits<quint32>::max();
    const auto one = [](quint32 readMs, quint32 writeMs, quint32 busyMs) { return counters(0s, 0, 0, readMs, 0, 0, writeMs, busyMs); };
    const auto next = [](quint32 readMs, quint32 writeMs, quint32 busyMs) { return counters(2s, 10, 0, readMs, 10, 0, writeMs, busyMs); };
    QCOMPARE(diskRates(one(most - 9, 0, 0), next(10, 0, 0))->response->ms, 1.0);
    QCOMPARE(diskRates(one(0, most - 9, 0), next(0, 10, 0))->response->ms, 1.0);
    QCOMPARE(diskRates(one(0, 0, most - 499), next(0, 0, 500))->activePercent, 50.0);
    // Their sum needs more than 32 bits.
    QCOMPARE(diskRates(one(0, 0, 0), next(most, most, 0))->response->ms, 2.0 * most / 20);
}

void DiskDataTest::busyLimit()
{
    const auto active = [](std::chrono::milliseconds elapsed, quint32 busy) {
        const auto rates = diskRates(counters(0s), counters(elapsed, 1, 2, 3, 0, 0, 0, busy));
        // Everything else survives an impossible busy time.
        return rates && rates->readBytesPerSecond > 0 && rates->response ? rates->activePercent : std::optional(-1.0);
    };
    QCOMPARE(active(2s, 2000), 100.0);
    QCOMPARE(active(2s, 2200), 100.0);
    QCOMPARE(active(2s, 2201), std::nullopt);
    QCOMPARE(active(500ms, 600), 100.0);
    QCOMPARE(active(500ms, 601), std::nullopt);
    QCOMPARE(active(2s, 1), 0.05);
}

void DiskDataTest::responses()
{
    const auto response = [](quint64 requests, quint32 ms) {
        return diskRates(counters(0s), counters(2s, requests, 0, ms))->response;
    };
    QCOMPARE(response(20, 8), (DiskResponse{0.4, 20}));
    QCOMPARE(response(19, 8), (DiskResponse{8 / 19.0, 19}));
    QCOMPARE(response(0, 0), std::nullopt);
    QCOMPARE(response(0, 8), std::nullopt);
    constexpr quint64 most = std::numeric_limits<quint64>::max();
    QCOMPARE(diskRates(counters(0s), counters(2s, most, 0, 1, 1))->response, std::nullopt);
}

void DiskDataTest::collector()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    f.set(u"nvme1n1"_s, u"stat"_s, statLine(1, 2, 3, 4, 5, 6, 7));
    DiskCollector collector(f.paths, f.clock());
    const auto inventory = *listDisks(f.paths);
    collector.setDisks(inventory);
    std::vector<DiskReading> output;
    QVERIFY(!collector.readCounters(output));
    QCOMPARE(output[0].counters->id, inventory.disks[0].id);
    QCOMPARE(output[0].counters->reads, 10ULL);
    QCOMPARE(output[1].counters->busyMs, 7U);
    QCOMPARE(output[0].counters->sampledAt, 100s);
    // The open file keeps working and follows the disk to a new position.
    f.set(u"nvme1n1"_s, u"stat"_s, statLine(2, 2, 3, 4, 5, 6, 7));
    DiskInventory swapped = inventory;
    swapped.disks.swapItemsAt(0, 1);
    collector.setDisks(swapped);
    QVERIFY(!collector.readCounters(output));
    QCOMPARE(output[0].counters->id, inventory.disks[1].id);
    QCOMPARE(output[0].counters->reads, 2ULL);
    QCOMPARE(output[1].counters->reads, 10ULL);
    // One unreadable disk doesn't take the other one along, and comes back by
    // itself: the scan finds an unchanged list and tells nobody.
    f.set(u"nvme1n1"_s, u"stat"_s, "1 2 3\n");
    QVERIFY(collector.readCounters(output));
    QVERIFY(!output[0].counters && output[1].counters);
    QCOMPARE(output[0].id, inventory.disks[1].id);
    f.set(u"nvme1n1"_s, u"stat"_s, statLine(3, 2, 3, 4, 5, 6, 7));
    QCOMPARE(*listDisks(f.paths), inventory);
    QVERIFY(!collector.readCounters(output));
    QCOMPARE(output[0].counters->reads, 3ULL);
    collector.setDisks({});
    QVERIFY(!collector.readCounters(output) && output.empty());
}

void DiskDataTest::unplug()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    DiskCollector collector(f.paths, f.clock());
    const auto inventory = *listDisks(f.paths);
    collector.setDisks(inventory);
    std::vector<DiskReading> output;
    QVERIFY(!collector.readCounters(output));
    struct stat info{};
    QCOMPARE(::stat(QFile::encodeName(f.path(u"sys/block/nvme0n1/stat"_s)).constData(), &info), 0);
    unplugged = info.st_ino;
    QVERIFY(collector.readCounters(output));
    QVERIFY(!output[0].counters);
    // Asks for a scan again, but less and less often.
    int scans = 0;
    for (int i = 0; i < 100; ++i) {
        scans += collector.readCounters(output);
        QVERIFY(!output[0].counters);
    }
    QCOMPARE(scans, 7);
    unplugged = 0;
    for (int i = 0; i < 32 && !output[0].counters; ++i)
        collector.readCounters(output);
    QVERIFY(output[0].counters);
}

// A list that changes for another disk must not restart the waiting.
void DiskDataTest::waitSurvivesNeighbours()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    auto inventory = *listDisks(f.paths);
    f.set(u"nvme0n1"_s, u"stat"_s, "bad\n");
    DiskCollector collector(f.paths, f.clock());
    std::vector<DiskReading> output;
    QList<int> scans;
    for (int call = 1; call <= 100; ++call) {
        if (call % 5 == 1) {
            inventory.disks[1].model = QString::number(call);
            collector.setDisks(inventory);
        }
        if (collector.readCounters(output))
            scans << call;
        QVERIFY(!output[0].counters && output[1].counters);
    }
    QCOMPARE(scans, (QList<int>{1, 2, 4, 8, 16, 32, 64, 96}));
}

void DiskDataTest::sameNameAgain()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    const auto first = *listDisks(f.paths);
    f.set(u"nvme0n1"_s, u"diskseq"_s, "9\n"); // Same name and slot, higher counters.
    f.set(u"nvme0n1"_s, u"stat"_s, statLine(1000, 100000, 5, 2000, 200000, 6, 50));
    DiskCollector collector(f.paths, f.clock());
    std::vector<DiskReading> output;
    collector.setDisks(first);
    QVERIFY(collector.readCounters(output));
    QVERIFY(!output[0].counters);
    const auto second = *listDisks(f.paths);
    QVERIFY(second.disks.front().id != first.disks.front().id);
    collector.setDisks(second);
    QVERIFY(!collector.readCounters(output));
    QCOMPARE(output[0].counters->reads, 1000ULL);
}

void DiskDataTest::mediaChange()
{
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"usb@1-1"_s});
    f.set(u"sda"_s, u"removable"_s, "1\n");
    f.set(u"sda"_s, u"events"_s, "media_change\n");
    const auto inventory = *listDisks(f.paths);
    QVERIFY(inventory.disks.front().exchangeableMedia);
    DiskCollector collector(f.paths, f.clock());
    collector.setDisks(inventory);
    std::vector<DiskReading> output;
    QVERIFY(!collector.readCounters(output));
    f.set(u"sda"_s, u"diskseq"_s, "50\n"); // The open stat file still works.
    QVERIFY(collector.readCounters(output));
    QVERIFY(!output[0].counters);
}

// When it can't be told whether the medium can change, watch the sequence.
void DiskDataTest::uncertainMedia()
{
    if (::geteuid() == 0)
        QSKIP("Root can read everything.");
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"usb@1-1"_s});
    f.set(u"sda"_s, u"events"_s, "media_change\n");
    const auto deny = [&](const QString &field, bool denied) {
        const QFile::Permissions readable = QFile::ReadOwner | QFile::WriteOwner;
        return QFile::setPermissions(f.path(u"sys/block/sda/"_s + field), denied ? QFile::Permissions() : readable);
    };
    QVERIFY(deny(u"events"_s, true) && deny(u"removable"_s, true));
    auto inventory = *listDisks(f.paths);
    QVERIFY(inventory.disks.front().exchangeableMedia);
    // A collector that wasn't told gets its guard with the corrected list.
    auto wrong = inventory;
    wrong.disks.front().exchangeableMedia = false;
    DiskCollector collector(f.paths, f.clock());
    collector.setDisks(wrong);
    std::vector<DiskReading> output;
    QVERIFY(!collector.readCounters(output));
    QVERIFY(deny(u"events"_s, false) && deny(u"removable"_s, false));
    collector.setDisks(*listDisks(f.paths));
    QVERIFY(!collector.readCounters(output));
    f.set(u"sda"_s, u"diskseq"_s, "12\n");
    f.set(u"sda"_s, u"stat"_s, statLine(777, 100, 5, 20, 200, 6, 50));
    QVERIFY(collector.readCounters(output));
    QVERIFY(!output[0].counters);
    // An unreadable sequence isn't an old kernel.
    QVERIFY(deny(u"diskseq"_s, true));
    QVERIFY(listDisks(f.paths)->disks.isEmpty());
}

void DiskDataTest::series()
{
    DiskSeries series;
    const auto sample = [&](std::chrono::nanoseconds at, quint64 n, bool details = false, bool suspended = false) {
        series.sample(counters(at, n, n * 2, 0, 0, 0, 0, quint32(n)), 2000ms, details, suspended);
    };
    sample(10s, 0);
    QVERIFY(series.history.isEmpty() && !series.rates && series.counters);
    sample(12s, 1000);
    QCOMPARE(series.history.size(), 1);
    QVERIFY(series.history.last().breakBefore);
    QCOMPARE(series.history.last().timeMs, 12000);
    QCOMPARE(series.history.last().readBytesPerSecond, 512000.0);
    QCOMPARE(series.history.last().activePercent, 50.0f);
    sample(12100ms, 1100, true); // Details only: new totals, same graph.
    QCOMPARE(series.history.size(), 1);
    QCOMPARE(series.counters->reads, 1100ULL);
    sample(14s, 3000);
    QCOMPARE(series.history.size(), 2);
    QVERIFY(!series.history.last().breakBefore);
    QCOMPARE(series.history.last().activePercent, 100.0f);
    // Impossible busy time: only that line has a gap.
    series.sample(counters(16s, 3001, 6100, 0, 0, 0, 0, 9000), 2000ms, false, false);
    QCOMPARE(series.history.size(), 3);
    QCOMPARE(series.history.last().activePercent, -1.0f);
    QVERIFY(series.history.last().readBytesPerSecond > 0 && !series.history.last().breakBefore);
}

void DiskDataTest::seriesGaps()
{
    const auto gap = [](auto interrupt) {
        DiskSeries series;
        series.sample(counters(10s, 10), 2000ms, false, false);
        series.sample(counters(12s, 20), 2000ms, false, false);
        interrupt(series);
        series.sample(counters(20s, 40), 2000ms, false, false);
        series.sample(counters(22s, 50), 2000ms, false, false);
        return series.history.size() == 2 && series.history.last().breakBefore;
    };
    QVERIFY(gap([](DiskSeries &s) { s.sample({}, 2000ms, false, false); }));
    QVERIFY(gap([](DiskSeries &s) { s.sample(counters(14s, 30), 2000ms, false, true); }));
    QVERIFY(gap([](DiskSeries &s) { s.sample(counters(14s, 5), 2000ms, false, false); }));
    QVERIFY(gap([](DiskSeries &s) { s.sample(counters(12s, 30), 2000ms, false, false); }));
    QVERIFY(gap([](DiskSeries &s) { s.sample(counters(14s, 30, 0, 0, 0, 0, 0, 0, {1, 2}), 2000ms, false, false); }));
    QVERIFY(gap([](DiskSeries &s) { s.stop(); }));
    // 2.25 times the longest interval since the last point, exactly and above.
    DiskSeries series;
    series.sample(counters(10s), 2000ms, false, false);
    series.sample(counters(14500ms), 2000ms, false, false);
    QCOMPARE(series.history.size(), 1);
    series.sample(counters(19001ms), 2000ms, false, false);
    QCOMPARE(series.history.size(), 1);
    series.noteInterval(5000);
    series.sample(counters(30s), 2000ms, false, false);
    QCOMPARE(series.history.size(), 2);
    series.expire(34500);
    QVERIFY(series.rates);
    series.expire(34501);
    QVERIFY(!series.rates);
}

void DiskDataTest::quickReset()
{
    DiskSeries series;
    series.sample(counters(10s, 100), 2000ms, false, false);
    series.sample(counters(12s, 200), 2000ms, false, false);
    series.sample(counters(12100ms, 300), 2000ms, true, false);
    // Below the quick reading, but above the baseline.
    series.sample(counters(14s, 250), 2000ms, false, false);
    QCOMPARE(series.history.size(), 1);
    series.sample(counters(16s, 260), 2000ms, false, false);
    QCOMPARE(series.history.size(), 2);
    QVERIFY(series.history.last().breakBefore);
    // The quick reading itself goes backwards.
    series.sample(counters(16100ms, 1), 2000ms, true, false);
    QVERIFY(!series.rates);
    series.sample(counters(18s, 2), 2000ms, false, false);
    QCOMPARE(series.history.size(), 3);
    QVERIFY(series.history.last().breakBefore);
}

void DiskDataTest::countingOff()
{
    DiskStore store;
    Disk disk;
    disk.id = {1, 1};
    disk.counting = true;
    store.setInventory({{disk}, 0});
    const auto sample = [&](std::chrono::nanoseconds at, quint64 n) {
        store.applySample({{disk.id, counters(at, n, n, 0, 0, 0, 0, quint32(n))}}, 2000ms, false, false, 0);
    };
    sample(10s, 0);
    sample(12s, 10);
    sample(14s, 10);
    sample(16s, 10);
    const auto *series = store.series(disk.id);
    QCOMPARE(series->history.size(), 3);
    QVERIFY(!series->totalsIncomplete && series->rates);
    disk.counting = false;
    store.setInventory({{disk}, 0});
    QCOMPARE(series->history.size(), 1); // Nobody knows whether it was idle.
    QCOMPARE(series->history.last().timeMs, 12000);
    QVERIFY(series->totalsIncomplete && !series->rates && !series->counters);
    sample(18s, 10);
    sample(20s, 10);
    QCOMPARE(series->history.size(), 1);
    disk.counting = true;
    store.setInventory({{disk}, 0});
    sample(22s, 10);
    sample(24s, 20);
    QCOMPARE(series->history.size(), 2);
    QVERIFY(series->history.last().breakBefore && series->totalsIncomplete);
}

void DiskDataTest::countingUnverified()
{
    DiskStore store;
    Disk disk;
    disk.id = {1, 1};
    store.setInventory({{disk}, 0});
    const auto sample = [&](std::chrono::nanoseconds at, quint64 n) {
        store.applySample({{disk.id, counters(at, n, n)}}, 2000ms, false, false, 0);
    };
    const auto *series = store.series(disk.id);
    sample(10s, 0);
    sample(12s, 0); // Idle, or not counted? Nobody has looked yet.
    QVERIFY(series->history.isEmpty() && !series->rates && series->counters);
    sample(14s, 5); // Moving counters answer that by themselves.
    QVERIFY(series->history.size() == 1 && series->rates);
    disk.counting = true;
    store.setInventory({{disk}, 0});
    sample(16s, 5);
    QCOMPARE(series->history.size(), 2);
    QVERIFY(!series->history.last().breakBefore && series->history.last().idle);
}

// Work can round to zero in every plotted value and still be work.
void DiskDataTest::quietWork()
{
    DiskSeries series;
    for (int i = 0; i < 4; ++i)
        series.sample(counters(std::chrono::seconds(10 + 2 * i), i), 2000ms, false, false);
    series.sample(counters(18s, 3, 0, 1), 2000ms, false, false); // Only a millisecond moved.
    series.sample(counters(20s, 3, 0, 1), 2000ms, false, false);
    QCOMPARE(series.history.size(), 5);
    QCOMPARE(series.history.last().activePercent, 0.0f);
    series.countingStopped();
    QCOMPARE(series.history.size(), 4);
    QCOMPARE(series.history.last().timeMs, 18000);
}

void DiskDataTest::sameInstant()
{
    for (const bool details : {false, true}) {
        DiskSeries series;
        series.sample(counters(10s, 1), 2000ms, false, false);
        series.sample(counters(12s, 2), 2000ms, false, false);
        series.sample(counters(12s, 3), 2000ms, details, false);
        QVERIFY(!series.rates);
        series.sample(counters(14s, 4), 2000ms, false, false); // Near enough to join otherwise.
        QCOMPARE(series.history.size(), 2);
        QVERIFY(series.history.last().breakBefore);
    }
}

void DiskDataTest::selection()
{
    DiskStore store;
    const auto disk = [](quint64 n) { Disk d; d.id = {n, n}; return d; };
    QVERIFY(!store.selected() && !store.selectAll());
    store.setInventory({{disk(1), disk(2)}, 0});
    QCOMPARE(store.selected()->id, (DiskId{1, 1}));
    QVERIFY(!store.select({9, 9}) && !store.select({1, 1}));
    QVERIFY(store.select({2, 2}));
    store.setInventory({{disk(3), disk(2), disk(1)}, 0}); // Follows the disk.
    QCOMPARE(store.selected()->id, (DiskId{2, 2}));
    store.setInventory({{disk(3), disk(1)}, 0});
    QCOMPARE(store.selected()->id, (DiskId{3, 3}));
    QVERIFY(store.selectAll() && !store.selectAll());
    QVERIFY(store.showsAll() && !store.selected());
    store.setInventory({{disk(4), disk(1)}, 0});
    QVERIFY(store.showsAll());
    store.setInventory({{disk(1)}, 0});
    QVERIFY(!store.showsAll());
    QCOMPARE(store.selected()->id, (DiskId{1, 1}));
    QVERIFY(!store.selectAll());
    store.setInventory({});
    QVERIFY(!store.showsAll() && !store.selected());
    store.setInventory({{disk(5), disk(1)}, 0});
    QVERIFY(!store.showsAll());
    QCOMPARE(store.selected()->id, (DiskId{5, 5}));
    QVERIFY(store.selectAll() && store.select({5, 5}));
    QCOMPARE(store.selected()->id, (DiskId{5, 5}));
}

// The first list may not know it yet. Then it's still the one to start with,
// unless the user has chosen (#501).
void DiskDataTest::systemDiskLate()
{
    const auto disk = [](quint64 n, std::optional<bool> system = {}) { Disk d; d.id = {n, n}; d.system = system; return d; };
    const DiskInventory early{{disk(1), disk(2), disk(3)}, 0}, late{{disk(3, true), disk(1, false), disk(2, false)}, 0};
    const auto after = [&](auto choose) {
        DiskStore store;
        store.setInventory(early);
        choose(store);
        store.setInventory(late);
        return store.selected() ? store.selected()->id.node : 0;
    };
    QCOMPARE(after([](DiskStore &) {}), 3ULL);
    QCOMPARE(after([](DiskStore &store) { store.select({2, 2}); }), 2ULL);
    QCOMPARE(after([](DiskStore &store) { store.select({1, 1}); }), 1ULL); // Also the one that was there already.
    QCOMPARE(after([](DiskStore &store) { store.selectAll(); }), 0ULL);
    // Only the first time: later it follows its disk like any other.
    DiskStore store;
    store.setInventory(late);
    store.setInventory({{disk(1, true), disk(3, false)}, 0});
    QCOMPARE(store.selected()->id, (DiskId{3, 3}));
    // The chosen one is gone, so the choice is as well.
    DiskStore gone;
    gone.setInventory(early);
    gone.select({2, 2});
    gone.setInventory({{disk(1), disk(3)}, 0});
    QCOMPARE(gone.selected()->id, (DiskId{1, 1}));
    gone.setInventory(late);
    QCOMPARE(gone.selected()->id, (DiskId{3, 3}));
}

void DiskDataTest::storeSample()
{
    DiskStore store;
    Disk a, b;
    a.id = {1, 1};
    b.id = {2, 2};
    a.counting = b.counting = true;
    store.setInventory({{a, b}, 0});
    const auto both = [&](std::chrono::nanoseconds at, quint64 n, DiskId second = {2, 2}) {
        store.applySample({{a.id, counters(at, n)}, {second, counters(at + 1ms, n, 0, 0, 0, 0, 0, 0, second)}},
                          2000ms, false, false, 5);
    };
    both(10s, 1);
    both(12s, 2);
    QCOMPARE(store.end(), 12001);
    QCOMPARE(store.series(a.id)->history.size(), 1);
    QCOMPARE(store.series(b.id)->history.size(), 1);
    both(14s, 3, {3, 3}); // A reading for a disk that isn't listed.
    QCOMPARE(store.series(a.id)->history.size(), 2);
    QCOMPARE(store.series(b.id)->history.size(), 1);
    QVERIFY(store.series(b.id)->rates); // Not mentioned, so not interrupted.
    store.setInventory({{b, a}, 0});
    both(16s, 4); // Read before the new order arrived.
    QCOMPARE(store.series(a.id)->history.size(), 3);
    QCOMPARE(store.series(b.id)->history.size(), 2);
    QVERIFY(!store.series(a.id)->history.last().breakBefore && !store.series(b.id)->history.last().breakBefore);
    store.applySample({{a.id, {}}, {b.id, counters(18s, 5, 0, 0, 0, 0, 0, 0, b.id)}}, 2000ms, false, false, 5);
    QVERIFY(!store.series(a.id)->rates && store.series(b.id)->rates); // A real failure is a gap.
    store.setInventory({{b}, 0});
    QVERIFY(!store.series(a.id));
    store.setInventory({{a, b}, 0}); // Back again: empty.
    QVERIFY(store.series(a.id)->history.isEmpty());
}

void DiskDataTest::mountInfo()
{
    const auto mounts = parseMountInfo(
        "36 35 98:0 / /mnt/with\\040space\\011tab\\134slash rw,noatime master:1 shared:2 - ext4 /dev/root rw\n"
        "37 35 0:50 /sub /x rw - btrfs /dev/disk\\040one rw\n"
        "38 35 98:1 / /none rw - vfat\n" // Too short.
        "x 35 98:1 / /bad rw - vfat /dev/a rw\n"
        "39 35 98 / /bad rw - vfat /dev/a rw\n"
        "40 35 98:2 / relative rw - vfat /dev/a rw\n"
        "41 35 98:3 / /last rw - xfs /dev/b rw");
    QCOMPARE(mounts.size(), 3);
    QCOMPARE(mounts[0].path, "/mnt/with space\ttab\\slash");
    QCOMPARE(mounts[0].id, 36);
    QCOMPARE(mounts[0].parent, 35);
    QCOMPARE(mounts[0].type, "ext4");
    QCOMPARE(mounts[1].root, "/sub");
    QCOMPARE(mounts[1].source, "/dev/disk one");
    QCOMPARE(mounts[2].path, "/last");
    QVERIFY(parseMountInfo("").isEmpty());
    Fixture f;
    QVERIFY(!readDiskMounts(f.paths)); // Unknown, not "nothing mounted".
    // Too long to read whole: the end could cover what comes before.
    f.write(u"proc/self/mountinfo"_s, QByteArray("36 35 98:0 / /x rw - ext4 /dev/a rw\n").repeated(260000));
    QVERIFY(!readDiskMounts(f.paths));
    f.write(u"proc/self/mountinfo"_s, QByteArray("36 35 98:0 / /x rw - ext4 /dev/a rw\n").repeated(1000));
    QCOMPARE(readDiskMounts(f.paths)->size(), 1000);
}

void DiskDataTest::mountedPartitions()
{
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.partition(u"sda"_s, u"sda1"_s, 10);
    f.partition(u"sda"_s, u"sda2"_s, 5000);
    f.mount(u"sda1"_s, "/boot", "vfat");
    f.mount(u"sda2"_s, "/", "ext4");
    f.mount(u"sdb"_s, "/mnt/whole", "xfs"); // Without a partition table.
    f.mount(u"0:30"_s, "/tmp", "tmpfs", "tmpfs");
    f.mount(u"8:200"_s, "/gone", "ext4"); // No such device any more.
    QCOMPARE(f.summary(), (QStringList{u"/=sda"_s, u"/boot=sda"_s, u"/mnt/whole=sdb"_s}));
    QCOMPARE(f.filesystems()[0].deviceBytes, 5000ULL * 512);
}

void DiskDataTest::stackedDevices()
{
    MountFixture f;
    for (int i = 0; i < 3; ++i) {
        const auto name = u"sd"_s + QChar(u'a' + i);
        f.sata(name, u"0000:0%1:00.0"_s.arg(i + 1));
        f.partition(name, name + u'1');
    }
    f.stack(u"dm-0"_s, {u"sda1"_s}); // LUKS.
    f.stack(u"dm-1"_s, {u"dm-0"_s, u"sdb1"_s}); // LVM on top, across two disks.
    f.stack(u"md0"_s, {u"sdb1"_s, u"sdc1"_s}); // RAID.
    f.mount(u"dm-1"_s, "/home", "ext4");
    f.mount(u"md0"_s, "/", "ext4");
    QCOMPARE(f.summary(), (QStringList{u"/=sdb,sdc"_s, u"/home=sda,sdb"_s}));
    // A link to a part that is gone.
    f.stack(u"dm-9"_s, {u"sda1"_s});
    QVERIFY(QFile::link(f.path(u"sys/nowhere"_s), f.path(u"sys/devices/virtual/block/dm-9/slaves/gone"_s)));
    f.mount(u"dm-9"_s, "/half", "ext4");
    QVERIFY(f.summary().contains(u"/half=sda incomplete"_s));
    // A part that isn't a listed disk, such as iSCSI.
    f.disk(u"sdd"_s, {u"platform@platform"_s, u"host7"_s, u"session1"_s, u"scsi@7:0:0:0"_s});
    f.number(f.canonical(u"sys/block/sdd"_s));
    f.stack(u"dm-2"_s, {u"sda1"_s, u"sdd"_s});
    f.mount(u"dm-2"_s, "/mixed", "ext4");
    f.mount(u"sdd"_s, "/remote", "ext4");
    QCOMPARE(f.summary().last(), u"/mixed=sda incomplete"_s);
    // A loop, which the kernel wouldn't build, ends as well.
    const auto a = f.canonical(u"sys/dev/block/8:%1"_s.arg(f.numbers.value(u"dm-0"_s)));
    QVERIFY(QFile::link(QFileInfo(f.path(u"sys/dev/block/8:%1"_s.arg(f.numbers.value(u"dm-1"_s)))).canonicalFilePath(),
                        f.path(a + u"/slaves/dm-1"_s)));
    QVERIFY(f.summary().contains(u"/home=sda,sdb"_s));
}

void DiskDataTest::btrfs()
{
    MountFixture f;
    for (int i = 0; i < 3; ++i) {
        const auto name = u"sd"_s + QChar(u'a' + i);
        f.sata(name, u"0000:0%1:00.0"_s.arg(i + 1));
        f.partition(name, name + u'1');
    }
    DiskSources sources;
    sources.deviceNumber = [&](const QByteArray &path) -> std::optional<quint64> {
        const auto name = QString::fromLatin1(path.sliced(5));
        const auto link = QFileInfo(f.path(u"sys/dev/block/8:%1"_s.arg(f.numbers.value(name, 999))));
        return link.exists() ? std::optional<quint64>(8ULL << 8 | quint64(f.numbers.value(name))) : std::nullopt;
    };
    // One disk, two subvolumes, as CachyOS installs it.
    f.mount(u"0:40"_s, "/", "btrfs", "/dev/sda1", "/@");
    f.mount(u"0:40"_s, "/home", "btrfs", "/dev/sda1", "/@home");
    f.mount(u"0:41"_s, "/data", "btrfs", "/dev/sdb1");
    f.mount(u"0:42"_s, "/srv", "nfs4", "server:/export");
    QCOMPARE(f.summary(sources), (QStringList{u"/=sda more"_s, u"/data=sdb more"_s})); // Without the sysfs folder.
    const auto members = [&](const QString &id, const QStringList &parts) {
        for (const auto &part : parts) {
            QDir().mkpath(f.path(u"sys/fs/btrfs/"_s + id + u"/devices"_s));
            QVERIFY(QFile::link(QFileInfo(f.path(u"sys/dev/block/8:%1"_s.arg(f.numbers.value(part)))).canonicalFilePath(),
                                f.path(u"sys/fs/btrfs/"_s + id + u"/devices/"_s + part)));
        }
    };
    const auto info = [&](const QString &id, int device, const QByteArray &missing) {
        f.write(u"sys/fs/btrfs/%1/devinfo/%2/missing"_s.arg(id).arg(device), missing);
    };
    info(u"first"_s, 1, "0\n");
    info(u"second"_s, 1, "0\n");
    info(u"second"_s, 2, "0\n");
    members(u"first"_s, {u"sda1"_s});
    members(u"second"_s, {u"sdb1"_s, u"sdc1"_s});
    QCOMPARE(f.summary(sources), (QStringList{u"/=sda"_s, u"/data=sdb,sdc"_s}));
    const auto system = [&](int disk) {
        auto inventory = f.list();
        markSystemDisks(inventory, *readDiskMounts(f.paths), f.paths, sources);
        return inventory.disks[disk].system;
    };
    QVERIFY(system(0) == true && system(1) == false);
    // Another device is missing: it has no link, only an entry.
    info(u"first"_s, 2, "1\n");
    QCOMPARE(f.summary(sources).front(), u"/=sda incomplete"_s);
    QVERIFY(system(0) == true && !system(1).has_value());
    // The entry says it's there, and there's no link for it either way.
    info(u"first"_s, 2, "0\n");
    QCOMPARE(f.summary(sources).front(), u"/=sda incomplete"_s);
    // Both agree on the number, and one isn't sure.
    QVERIFY(QDir(f.path(u"sys/fs/btrfs/first/devinfo/2"_s)).removeRecursively());
    QCOMPARE(f.summary(sources).front(), u"/=sda"_s);
    for (const auto *missing : {"1\n", "", "?\n"}) {
        info(u"first"_s, 1, missing);
        QCOMPARE(f.summary(sources).front(), u"/=sda incomplete"_s);
    }
    QVERIFY(QDir(f.path(u"sys/fs/btrfs/first/devinfo"_s)).removeRecursively()); // Older than Linux 5.6.
    QCOMPARE(f.summary(sources).front(), u"/=sda incomplete"_s);
}

void DiskDataTest::bindMounts()
{
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.partition(u"sda"_s, u"sda1"_s);
    f.partition(u"sda"_s, u"sda2"_s);
    f.mount(u"sda1"_s, "/a", "ext4", "/dev/x", "/folder"); // Shorter, but only a folder of it.
    f.mount(u"sda1"_s, "/mnt/long", "ext4");
    f.mount(u"sda1"_s, "/mnt/longer", "ext4");
    f.mount(u"sda2"_s, "/var/home", "ext4");
    f.mount(u"sda2"_s, "/home", "ext4", "/dev/x", "/people");
    QCOMPARE(f.summary(), (QStringList{u"/home=sda"_s, u"/mnt/long=sda"_s}));
}

// The best place is hidden, another one of the same filesystem isn't.
void DiskDataTest::coveredBindMount()
{
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    const int data = f.mount(u"sda"_s, "/data", "ext4");
    const int longer = f.mount(u"sda"_s, "/mnt/longer", "ext4");
    const auto only = [&] { return f.filesystems().front(); };
    QCOMPARE(f.filesystems().size(), 1);
    QVERIFY(only().reachable && only().mount.id == data);
    f.mount(u"0:9"_s, "/data", "tmpfs", "t");
    QVERIFY(only().reachable);
    QCOMPARE(only().mount.id, longer);
    QCOMPARE(only().way, (QList<int>{longer, 21})); // Nothing left of the first try.
    QCOMPARE(diskSpaceRule(only(), f.list()), DiskSpaceRule::Always);
    // All hidden: the best one again, and nobody asks it.
    f.mount(u"0:9"_s, "/mnt", "tmpfs", "t");
    QVERIFY(!only().reachable);
    QCOMPARE(only().mount.id, data);
    QCOMPARE(diskSpaceRule(only(), f.list()), DiskSpaceRule::Never);
}

void DiskDataTest::unplacedPools_data()
{
    QTest::addColumn<QByteArray>("type");
    QTest::addColumn<QByteArray>("source");
    QTest::addColumn<bool>("unplaced");
    QTest::newRow("zfs") << QByteArray("zfs") << QByteArray("rpool/ROOT/default") << true;
    QTest::newRow("bcachefs, two") << QByteArray("bcachefs") << QByteArray("/dev/sda1:/dev/sdb1") << true;
    QTest::newRow("bcachefs, no sysfs") << QByteArray("bcachefs") << QByteArray("/dev/sda1") << true;
    QTest::newRow("btrfs, gone") << QByteArray("btrfs") << QByteArray("/dev/sdz9") << true;
    // None of these is on a local disk.
    QTest::newRow("server") << QByteArray("nfs4") << QByteArray("server:/export") << false;
    QTest::newRow("memory") << QByteArray("tmpfs") << QByteArray("tmpfs") << false;
    QTest::newRow("portal") << QByteArray("fuse") << QByteArray("/dev/fuse") << false;
    QTest::newRow("container") << QByteArray("overlay") << QByteArray("overlay") << false;
}

// The app ends while a tool still waits, for a FUSE server for example (#511).
void DiskDataTest::diskToolsEnd()
{
    QTemporaryDir folder;
    const auto file = QFile::encodeName(folder.filePath(u"pid"_s));
    const pid_t app = ::fork();
    QVERIFY(app >= 0);
    if (app == 0) {
        std::thread([&] { runDiskTool({"sh", "-c", "echo $$ > " + file + "; exec sleep 20"}); }).detach();
        for (int wait = 0; wait < 300 && ::access(file.constData(), F_OK) != 0; ++wait)
            ::usleep(10000);
        ::usleep(100000);
        ::_exit(0);
    }
    int status = 0;
    QCOMPARE(::waitpid(app, &status, 0), app);
    QFile pid(folder.filePath(u"pid"_s));
    QVERIFY(pid.open(QIODevice::ReadOnly));
    const auto tool = pid.readAll().trimmed();
    QVERIFY(tool.toInt() > 1);
    // Zombie, dead or nothing to read any more: it has ended, and only its new
    // parent has to notice. All three can follow each other (#517).
    const auto alive = [&] {
        QFile stat(u"/proc/"_s + QString::fromLatin1(tool) + u"/stat"_s);
        const auto text = stat.open(QIODevice::ReadOnly) ? stat.readAll() : QByteArray();
        const auto state = text.indexOf(") ");
        return state > 0 && !QByteArrayView("ZXx").contains(text.at(state + 2));
    };
    QTRY_VERIFY_WITH_TIMEOUT(!alive(), 2000);
}

void DiskDataTest::ntfs3g_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<bool>("known");
    QTest::newRow("full") << QByteArray("4096 1000 250 250\n") << true;
    QTest::newRow("empty disk") << QByteArray("4096 1000 1000 1000\n") << true;
    QTest::newRow("may not ask") << QByteArray("4096 0 0 0\n") << false;
    QTest::newRow("no answer") << QByteArray() << false;
    QTest::newRow("more free than there is") << QByteArray("4096 10 20 20\n") << false;
    QTest::newRow("overflow") << QByteArray("4096 18446744073709551615 0 0\n") << false;
    QTest::newRow("too few") << QByteArray("4096 1000 250\n") << false;
    QTest::newRow("words") << QByteArray("4096 1000 ? 250\n") << false;
}

// Another program answers for fuseblk, so it's never asked directly.
void DiskDataTest::ntfs3g()
{
    QFETCH(QByteArray, text);
    QFETCH(bool, known);
    DiskMountWatch watch;
    const auto mounts = readDiskMounts({}, &watch);
    QVERIFY(mounts);
    const auto root = std::ranges::find(mounts->crbegin(), mounts->crend(), QByteArray("/"), &DiskMount::path);
    QVERIFY(root != mounts->crend());
    DiskFilesystem filesystem;
    filesystem.mount = *root;
    filesystem.mount.type = "fuseblk";
    filesystem.way = {root->id};
    DiskSources sources;
    int calls = 0;
    sources.tool = [&](const QByteArrayList &arguments) {
        ++calls;
        return arguments[0] == "stat" && !text.isEmpty() ? std::optional(text) : std::nullopt;
    };
    spaceCalls = 0;
    const auto answer = readDiskSpace(filesystem, watch, {}, sources);
    QCOMPARE(calls, 1);
    QCOMPARE(spaceCalls.load(), 0);
    QCOMPARE(answer.space.has_value(), known);
    if (text.startsWith("4096 1000 250 "))
        QCOMPARE(*answer.space, (DiskSpace{4096000, 3072000, 1024000}));
    QVERIFY(!readDiskSpace(filesystem, watch, [](quint64) { return false; }, sources).space);
    QCOMPARE(calls, 1); // Nobody wants it.
    // Something was mounted meanwhile. A closed pipe stands for the event.
    int ends[2];
    QCOMPARE(::pipe2(ends, O_CLOEXEC), 0);
    DiskMountWatch old(ends[0]);
    sources.tool = [&](const QByteArrayList &) { ::close(ends[1]); return std::optional(text); };
    const auto late = readDiskSpace(filesystem, old, {}, sources);
    QVERIFY(!late.space && late.replaced);
}

// Before Linux 5.15 the folder of a disk that has gone still looks the same.
void DiskDataTest::unplugWithoutSequence()
{
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:01:00.0"_s});
    QVERIFY(QFile::remove(f.path(u"sys/block/sda/diskseq"_s)));
    DiskSources sources;
    QCOMPARE(listDisks(f.paths, sources)->disks.size(), 1);
    sources.model = [&](const QString &) {
        QFile::remove(f.path(u"sys/block/sda/stat"_s)); // Unplugged while it's being read.
        return u"Half"_s;
    };
    bool complete = false;
    QCOMPARE(listDisks(f.paths, sources, nullptr, &complete)->disks.size(), 0);
    QVERIFY(complete);
}

void DiskDataTest::neverAsked_data()
{
    QTest::addColumn<QByteArray>("type");
    QTest::addColumn<int>("rule");
    for (const auto *type : {"ext4", "ext3", "ext2", "xfs", "btrfs", "f2fs", "exfat", "ntfs3"})
        QTest::newRow(type) << QByteArray(type) << int(DiskSpaceRule::Always);
    for (const auto *type : {"fuseblk.new", "fuse", "fuse.sshfs", "zfs", "bcachefs", "nfs4", "iso9660", "new"})
        QTest::newRow(type) << QByteArray(type) << int(DiskSpaceRule::Never);
    for (const auto *type : {"vfat", "ntfs", "fuseblk"})
        QTest::newRow(type) << QByteArray(type) << int(DiskSpaceRule::Always); // On a built-in SSD.
}

void DiskDataTest::neverAsked()
{
    QFETCH(QByteArray, type);
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/x", type);
    if (type == "btrfs") {
        QVERIFY(diskFilesystems(*readDiskMounts(f.paths), f.list(), f.paths).front().moreDisks);
        QCOMPARE(diskSpaceRule(diskFilesystems(*readDiskMounts(f.paths), f.list(), f.paths).front(), f.list()), DiskSpaceRule::Never);
        QVERIFY(QDir().mkpath(f.path(u"sys/fs/btrfs/x/devices"_s)));
        QVERIFY(QFile::link(QFileInfo(f.path(u"sys/block/sda"_s)).canonicalFilePath(), f.path(u"sys/fs/btrfs/x/devices/sda"_s)));
        QCOMPARE(diskSpaceRule(diskFilesystems(*readDiskMounts(f.paths), f.list(), f.paths).front(), f.list()), DiskSpaceRule::Never);
        f.write(u"sys/fs/btrfs/x/devinfo/1/missing"_s, "0\n");
    }
    auto inventory = f.list();
    readDiskType(inventory.disks.front(), f.paths);
    const auto filesystems = diskFilesystems(*readDiskMounts(f.paths), inventory, f.paths);
    QCOMPARE(filesystems.size(), 1); // Listed all the same.
    QTEST(int(diskSpaceRule(filesystems.front(), inventory)), "rule");
    if (type != "vfat" && type != "fuseblk")
        return;
    inventory.disks.front().motor = true;
    QCOMPARE(diskSpaceRule(filesystems.front(), inventory), DiskSpaceRule::WhenAwake);
    inventory.disks.front().motor.reset(); // When in doubt.
    QCOMPARE(diskSpaceRule(filesystems.front(), inventory), DiskSpaceRule::WhenAwake);
}

void DiskDataTest::hiddenMounts()
{
    const auto reachable = [](auto mounts) {
        MountFixture f;
        f.sata(u"sda"_s, u"0000:01:00.0"_s);
        f.sata(u"sdb"_s, u"0000:02:00.0"_s);
        f.root();
        mounts(f);
        const auto list = f.filesystems();
        const auto found = std::ranges::find(list, QByteArray("/mnt/disk"), [](const DiskFilesystem &x) { return x.mount.path; });
        if (found == list.end())
            return false;
        // The type alone would be fine to ask, so only its place decides.
        return diskSpaceRule(*found, f.list()) == DiskSpaceRule::Always;
    };
    QVERIFY(reachable([](MountFixture &f) { f.mount(u"sda"_s, "/mnt/disk", "ext4"); }));
    // Something else on top of it, or on a folder above.
    QVERIFY(!reachable([](MountFixture &f) { f.mount(u"sda"_s, "/mnt/disk", "ext4"); f.mount(u"0:9"_s, "/mnt/disk", "nfs4", "s:/x"); }));
    QVERIFY(!reachable([](MountFixture &f) { f.mount(u"sda"_s, "/mnt/disk", "ext4"); f.mount(u"0:9"_s, "/mnt", "tmpfs", "t"); }));
    // The way there leads through a server.
    QVERIFY(!reachable([](MountFixture &f) { f.mount(u"0:9"_s, "/mnt", "nfs4", "s:/x"); f.mount(u"sda"_s, "/mnt/disk", "ext4"); }));
    QVERIFY(!reachable([](MountFixture &f) { f.mount(u"0:9"_s, "/mnt", "autofs", "a"); f.mount(u"sda"_s, "/mnt/disk", "ext4"); }));
    // systemd's automount below the real one, and a neighbour with a similar name.
    QVERIFY(reachable([](MountFixture &f) { f.mount(u"0:9"_s, "/mnt/disk", "autofs", "a"); f.mount(u"sda"_s, "/mnt/disk", "ext4"); }));
    QVERIFY(reachable([](MountFixture &f) { f.mount(u"0:9"_s, "/mnt/di", "nfs4", "s:/x"); f.mount(u"sda"_s, "/mnt/disk", "ext4"); }));
    // Mounted later on the folder above, it only counts where it covers.
    QVERIFY(reachable([](MountFixture &f) { f.mount(u"sda"_s, "/mnt/disk", "ext4"); f.mount(u"0:9"_s, "/mnt/disk/sub", "nfs4", "s:/x"); }));
    // A list without a way up to / proves nothing.
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.mount(u"sda"_s, "/mnt/disk", "ext4");
    QVERIFY(!f.filesystems().front().reachable);
}

void DiskDataTest::systemDisks()
{
    using Answers = QList<std::optional<bool>>;
    const auto answers = [](auto mounts) {
        MountFixture f;
        for (int i = 0; i < 3; ++i)
            f.sata(u"sd"_s + QChar(u'a' + i), u"0000:0%1:00.0"_s.arg(i + 1));
        mounts(f);
        QMap<QByteArray, std::optional<bool>> result;
        for (const auto &disk : f.list().disks)
            result[disk.kernelName] = disk.system;
        return result.values();
    };
    QCOMPARE(answers([](MountFixture &f) { f.mount(u"sdb"_s, "/", "ext4"); }), (Answers{false, true, false}));
    QCOMPARE(answers([](MountFixture &f) { f.stack(u"md0"_s, {u"sda"_s, u"sdc"_s}); f.mount(u"md0"_s, "/", "ext4"); }), (Answers{true, false, true}));
    // Not certain: unknown, never "No".
    QCOMPARE(answers([](MountFixture &) {}), (Answers{{}, {}, {}}));
    QCOMPARE(answers([](MountFixture &f) { f.mount(u"0:5"_s, "/", "overlay", "live"); }), (Answers{{}, {}, {}}));
    QCOMPARE(answers([](MountFixture &f) {
        f.disk(u"sdz"_s, {u"platform@platform"_s, u"host7"_s, u"session1"_s, u"scsi@7:0:0:0"_s}); // iSCSI, so not listed.
        f.number(f.canonical(u"sys/block/sdz"_s));
        f.stack(u"dm-0"_s, {u"sdb"_s, u"sdz"_s});
        f.mount(u"dm-0"_s, "/", "ext4");
    }), (Answers{{}, true, {}}));
    // Whatever was at / before doesn't matter.
    QCOMPARE(answers([](MountFixture &f) { f.mount(u"sda"_s, "/", "ext4"); f.mount(u"sdc"_s, "/", "ext4"); }), (Answers{false, false, true}));
    // It comes first, whatever its slot.
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.mount(u"sdb"_s, "/", "ext4");
    QCOMPARE(f.names(), (QByteArrayList{"sdb", "sda"}));
}

void DiskDataTest::mountNames_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<QString>("shown");
    QTest::newRow("root") << QByteArray("/") << u"/"_s;
    QTest::newRow("home") << QByteArray("/home") << u"/home"_s;
    QTest::newRow("label") << QByteArray("/run/media/someone/My Stick") << u"My Stick"_s;
    QTest::newRow("old") << QByteArray("/media/someone/DATA") << u"DATA"_s;
    QTest::newRow("deeper") << QByteArray("/run/media/someone/a/b") << u"b"_s;
    QTest::newRow("below an id") << QByteArray("/run/media/someone/1A2B-3C4D/sub") << u"sub"_s;
    QTest::newRow("fat id") << QByteArray("/run/media/someone/1A2B-3C4D") << QString();
    QTest::newRow("uuid") << QByteArray("/run/media/someone/01234567-89ab-cdef-0123-456789abcdef") << QString();
    QTest::newRow("ntfs id") << QByteArray("/media/someone/0123456789ABCDEF") << QString();
    QTest::newRow("fat id again") << QByteArray("/run/media/someone/1A2B-3C4D1") << QString(); // The folder existed.
    QTest::newRow("disc id") << QByteArray("/run/media/someone/2026-12-22-10-30-00-00") << QString();
    QTest::newRow("date") << QByteArray("/run/media/someone/2026-12-22") << u"2026-12-22"_s;
    QTest::newRow("plain date") << QByteArray("/run/media/someone/20261222") << u"20261222"_s;
    QTest::newRow("hex word") << QByteArray("/run/media/someone/DEADBEEF") << u"DEADBEEF"_s;
    QTest::newRow("almost an id") << QByteArray("/run/media/someone/1234567-ABCD") << u"1234567-ABCD"_s;
    QTest::newRow("short word") << QByteArray("/run/media/someone/CAFE") << u"CAFE"_s;
    QTest::newRow("no volume") << QByteArray("/media/disk") << u"/media/disk"_s;
    QTest::newRow("elsewhere") << QByteArray("/mnt/1A2B-3C4D") << u"/mnt/1A2B-3C4D"_s; // The user's own choice.
}

void DiskDataTest::mountNames()
{
    QFETCH(QByteArray, path);
    const auto name = diskMountName(path);
    QTEST(name.shown, "shown");
    // No tooltip gives an identifier away either.
    const bool identifier = path.contains("1A2B-3C4D") || path.contains("012345") || path.contains("-10-30-");
    QCOMPARE(name.path.isEmpty(), identifier && !path.startsWith("/mnt"));
    if (!name.path.isEmpty())
        QCOMPARE(name.path, QString::fromUtf8(path));
}

void DiskDataTest::awake()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    const auto disk = listDisks(f.paths)->disks.front();
    QVERIFY(diskAwake(disk, f.paths)); // Nothing up there can sleep.
    const auto pci = u"sys/devices/pci0000:00/0000:01:00.0/"_s;
    f.write(u"sys/block/nvme0n1/power/runtime_status"_s, "unsupported\n");
    f.write(pci + u"nvme/nvme0/power/runtime_status"_s, "unsupported\n");
    for (const auto &[status, expected] : {std::pair("active\n", true), std::pair("suspended\n", false),
             std::pair("suspending\n", false), std::pair("resuming\n", false), std::pair("error\n", false), std::pair("", false)}) {
        f.write(pci + u"power/runtime_status"_s, status);
        QCOMPARE(diskAwake(disk, f.paths), expected);
    }
    // The same with the files known from the list.
    f.write(pci + u"power/runtime_status"_s, "active\n");
    const auto listed = listDisks(f.paths)->disks.front();
    QCOMPARE(listed.power.size(), 3);
    const auto before = listDisks(f.paths);
    QCOMPARE(listDisks(f.paths, {}, &*before)->disks.front(), listed); // Taken over by the next list.
    QVERIFY(diskAwake(listed, f.paths));
    for (const auto &file : {u"sys/block/nvme0n1/power/runtime_status"_s, pci + u"nvme/nvme0/power/runtime_status"_s, pci + u"power/runtime_status"_s}) {
        for (const auto &[status, expected] : {std::pair("active\n", true), std::pair("unsupported\n", true), std::pair("suspended\n", false),
                 std::pair("suspending\n", false), std::pair("resuming\n", false), std::pair("error\n", false), std::pair("", false),
                 std::pair("active and more than fits\n", false)}) {
            f.write(file, status);
            QCOMPARE(diskAwake(listed, f.paths), expected);
        }
        f.write(file, "active\n");
    }
    // One of them is gone, and only that: the others still decide.
    QVERIFY(QFile::remove(f.path(pci + u"nvme/nvme0/power/runtime_status"_s)));
    QVERIFY(diskAwake(listed, f.paths));
    f.write(pci + u"power/runtime_status"_s, "suspended\n");
    QVERIFY(!diskAwake(listed, f.paths));
    f.remove(u"nvme0n1"_s);
    QVERIFY(!diskAwake(disk, f.paths));
    QVERIFY(!diskAwake(listed, f.paths));
}

// Its own folder is virtual and says nothing about the controllers.
void DiskDataTest::awakeMultipath()
{
    Fixture f;
    f.nvme(u"nvme0c0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme0c1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    f.set(u"nvme0c0n1"_s, u"hidden"_s, "1\n");
    f.set(u"nvme0c1n1"_s, u"hidden"_s, "1\n");
    f.disk(u"nvme0n1"_s, {u"virtual"_s, u"nvme-subsystem"_s, u"nvme-subsys0"_s});
    const auto subsystem = f.path(u"sys/devices/virtual/nvme-subsystem/nvme-subsys0/"_s);
    for (const auto &[pci, name] : {std::pair(u"0000:01:00.0"_s, u"nvme0"_s), std::pair(u"0000:02:00.0"_s, u"nvme1"_s)})
        QVERIFY(QFile::link(f.path(u"sys/devices/pci0000:00/"_s + pci + u"/nvme/"_s + name), subsystem + name));
    const auto disk = listDisks(f.paths)->disks.front();
    QVERIFY(disk.multipath && diskAwake(disk, f.paths));
    f.write(u"sys/devices/pci0000:00/0000:02:00.0/power/runtime_status"_s, "suspended\n");
    QVERIFY(!diskAwake(disk, f.paths));
}

void DiskDataTest::thermometer()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    const auto disk = listDisks(f.paths)->disks.front();
    const auto sensor = u"sys/devices/pci0000:00/0000:01:00.0/nvme/nvme0/hwmon3/"_s;
    DiskThermometer thermometer;
    QVERIFY(!thermometer.open(disk, f.paths));
    f.write(sensor + u"name"_s, "nvme\n");
    f.write(sensor + u"temp1_input"_s, "38850\n");
    f.write(sensor + u"temp1_max"_s, "89850\n");
    f.write(sensor + u"temp1_crit"_s, "93850\n");
    QVERIFY(thermometer.open(disk, f.paths));
    QCOMPARE(thermometer.readCelsius(), 39); // Rounded, not cut off.
    QVERIFY(!thermometer.warning() && !thermometer.critical()); // Not asked yet.
    // Read, and not kept: still to be read.
    auto limit = thermometer.readNextLimit();
    QVERIFY(limit.celsius == 90 && !limit.failed && !thermometer.warning());
    limit = thermometer.readNextLimit();
    thermometer.keep(limit);
    QCOMPARE(thermometer.warning(), 90);
    QVERIFY(!thermometer.critical() && thermometer.needsLimit());
    thermometer.keep(thermometer.readNextLimit());
    QCOMPARE(thermometer.critical(), 94);
    QVERIFY(!thermometer.needsLimit());
    // Three failures in a row end it, two don't.
    for (const auto *bad : {"", "x\n", "200000\n"}) {
        QVERIFY(!thermometer.finished());
        f.write(sensor + u"temp1_input"_s, bad);
        QVERIFY(!thermometer.readCelsius());
        if (*bad == '\0') {
            f.write(sensor + u"temp1_input"_s, "40000\n");
            QVERIFY(thermometer.readCelsius());
            f.write(sensor + u"temp1_input"_s, "");
            QVERIFY(!thermometer.readCelsius());
        }
    }
    QVERIFY(thermometer.finished());
    f.write(sensor + u"temp1_input"_s, "40000\n");
    QVERIFY(!thermometer.readCelsius());
    f.write(sensor + u"temp1_max"_s, "0\n");
    f.write(sensor + u"temp1_crit"_s, "130000\n");
    QVERIFY(thermometer.open(disk, f.paths)); // The next visit.
    QCOMPARE(thermometer.readCelsius(), 40);
    thermometer.keep(thermometer.readNextLimit());
    thermometer.keep(thermometer.readNextLimit());
    QVERIFY(!thermometer.warning() && !thermometer.critical()); // Limits nobody can mean.
    QVERIFY(!thermometer.needsLimit());
    // The open folder belongs to this drive, whatever comes to its place.
    f.remove(u"nvme0n1"_s);
    QVERIFY(!thermometer.open(disk, f.paths));
}

// One that fails is tried again with the next temperature, three times in all,
// and doesn't hold back the other one.
void DiskDataTest::limitsFail()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    const auto disk = listDisks(f.paths)->disks.front();
    const auto sensor = u"sys/devices/pci0000:00/0000:01:00.0/nvme/nvme0/hwmon3/"_s;
    f.write(sensor + u"name"_s, "nvme\n");
    f.write(sensor + u"temp1_input"_s, "39000\n");
    f.write(sensor + u"temp1_crit"_s, "94000\n");
    QDir().mkpath(f.path(sensor + u"temp1_max"_s)); // Reading a folder fails, and it does exist.
    DiskThermometer thermometer;
    const auto round = [&] {
        if (!thermometer.readCelsius())
            return -1;
        int asked = 0;
        for (; thermometer.needsLimit(); ++asked)
            thermometer.keep(thermometer.readNextLimit());
        return asked;
    };
    QVERIFY(thermometer.open(disk, f.paths));
    QCOMPARE(round(), 2);
    QVERIFY(!thermometer.warning() && thermometer.critical() == 94);
    QCOMPARE(round(), 1); // The other one is known.
    QVERIFY(QDir(f.path(sensor + u"temp1_max"_s)).removeRecursively());
    f.write(sensor + u"temp1_max"_s, "90000\n");
    QCOMPARE(round(), 1);
    QCOMPARE(thermometer.warning(), 90);
    QCOMPARE(round(), 0);
    // It never works.
    QVERIFY(QFile::remove(f.path(sensor + u"temp1_max"_s)));
    QDir().mkpath(f.path(sensor + u"temp1_max"_s));
    QVERIFY(thermometer.open(disk, f.paths));
    QCOMPARE(round(), 2);
    QCOMPARE(round(), 1);
    QCOMPARE(round(), 1);
    QCOMPARE(round(), 0);
    // Not having one isn't a failure.
    QVERIFY(QDir(f.path(sensor + u"temp1_max"_s)).removeRecursively());
    QVERIFY(thermometer.open(disk, f.paths));
    QCOMPARE(round(), 2);
    QCOMPARE(round(), 0);
}

void DiskDataTest::thermometerRules()
{
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:02:00.0"_s});
    const auto sensor = u"sys/devices/pci0000:00/0000:02:00.0/hwmon/hwmon4/"_s;
    f.write(sensor + u"name"_s, "drivetemp\n");
    f.write(sensor + u"temp1_input"_s, "30000\n");
    auto disk = listDisks(f.paths)->disks.front();
    DiskThermometer thermometer;
    QVERIFY(!thermometer.open(disk, f.paths)); // Not known to be an SSD yet.
    disk.type = DiskType::Ssd;
    QVERIFY(thermometer.open(disk, f.paths) && thermometer.readCelsius());
    disk.type = DiskType::HardDisk; // It could keep it spinning.
    QVERIFY(!thermometer.open(disk, f.paths) && !thermometer.readCelsius());
    disk.type = DiskType::Usb;
    QVERIFY(!thermometer.open(disk, f.paths));
    disk.type = DiskType::Ssd;
    disk.multipath = true;
    QVERIFY(!thermometer.open(disk, f.paths));
    disk.multipath = false;
    disk.available = false;
    QVERIFY(!thermometer.open(disk, f.paths));
    disk.available = true;
    f.write(sensor + u"name"_s, "other\n");
    QVERIFY(!thermometer.open(disk, f.paths));
}

// The real call on this computer's /.
void DiskDataTest::realSpace()
{
    DiskMountWatch watch;
    const auto mounts = readDiskMounts({}, &watch);
    QVERIFY(mounts);
    const auto root = std::find_if(mounts->crbegin(), mounts->crend(), [](const DiskMount &m) { return m.path == "/"; });
    if (root == mounts->crend())
        QSKIP("No / in the mount list.");
    DiskFilesystem filesystem;
    filesystem.mount = *root;
    filesystem.way = {root->id};
    struct statvfs expected{};
    QCOMPARE(::statvfs("/", &expected), 0);
    const auto answer = readDiskSpace(filesystem, watch);
    QVERIFY(answer.space && !answer.replaced);
    QCOMPARE(answer.space->bytes, quint64(expected.f_blocks) * expected.f_frsize);
    QVERIFY(!readDiskSpace(filesystem, watch, [](quint64) { return false; }).space); // Nobody wants it any more.
    QCOMPARE(answer.identity, diskMountIdentity(filesystem, watch));
    QCOMPARE(answer.identity, diskMountIdentity(filesystem, watch));
    // Something was mounted since: even the right number can be another mount.
    // A closed pipe stands for the event.
    int ends[2];
    QCOMPARE(::pipe2(ends, O_CLOEXEC), 0);
    ::close(ends[1]);
    DiskMountWatch old(ends[0]);
    QVERIFY(old.changed());
    // The kernel tells only once, so from here on the file is quiet.
    const int quiet = ::open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
    QCOMPARE(::dup3(quiet, ends[0], O_CLOEXEC), ends[0]);
    ::close(quiet);
    QVERIFY(old.changed());
    QVERIFY(!readDiskSpace(filesystem, old).space && readDiskSpace(filesystem, old).replaced);
    QCOMPARE(diskMountIdentity(filesystem, old), 0ULL);
    // It changes while the way is walked: not one more step.
    for (int step = 1; step <= 4; ++step) { // The fourth is the end of the way.
        const int file = ::open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
        QVERIFY(file >= 0 && ::pipe2(ends, O_CLOEXEC) == 0);
        ::close(ends[1]);
        DiskMountWatch walked(file);
        auto deep = filesystem;
        deep.mount.path = "/usr/share/doc";
        int seen = 0;
        steps = 0;
        setReadHook([&](const QByteArray &path) {
            if (path.contains("/fdinfo") && ++seen == step)
                ::dup3(ends[0], file, O_CLOEXEC);
        });
        const auto stopped = readDiskSpace(deep, walked);
        setReadHook({});
        ::close(ends[0]);
        if (seen < step)
            break; // Another mount on the way here.
        QVERIFY(stopped.replaced && !stopped.space);
        QCOMPARE(steps.load(), step - 1);
    }
    DiskMountWatch none; // Can't tell, so it doesn't count either.
    QVERIFY(!readDiskSpace(filesystem, none).space);
    auto other = filesystem;
    other.mount.id += 100000; // Not the mount that is there.
    other.way = {root->id, other.mount.id};
    QVERIFY(!readDiskSpace(other, watch).space && readDiskSpace(other, watch).replaced);
    other.way = {other.mount.id}; // And not on the way either.
    QVERIFY(!readDiskSpace(other, watch).space && readDiskSpace(other, watch).replaced);
    other = filesystem;
    other.mount.path = "/no/such/place";
    QVERIFY(!readDiskSpace(other, watch).space && readDiskSpace(other, watch).replaced);
    other.mount.path = "/usr/../usr";
    QVERIFY(!readDiskSpace(other, watch).space);
    // A real one below / goes the whole way, and a link isn't followed.
    const auto tmp = std::find_if(mounts->crbegin(), mounts->crend(), [](const DiskMount &m) { return m.path == "/proc"; });
    if (tmp != mounts->crend() && tmp->parent == root->id) {
        other = filesystem;
        other.mount = *tmp;
        other.way = {tmp->id, root->id};
        QVERIFY(readDiskSpace(other, watch).space);
        other.way = {tmp->id}; // Its place is right, and the way there isn't.
        QVERIFY(!readDiskSpace(other, watch).space && readDiskSpace(other, watch).replaced);
        other.way = {tmp->id, root->id};
        other.mount.path = "/proc/self/root/proc";
        QVERIFY(!readDiskSpace(other, watch).space);
    }
}

namespace
{
// Runs looks on a real scanner and keeps the newest findings.
struct LookFixture : MountFixture {
    std::mutex mutex;
    DiskFindings last;
    QByteArrayList asked;
    std::function<void()> wait;
    std::function<void(const DiskFindings &)> check;
    std::function<void()> published;
    std::function<std::optional<quint64>(const QByteArray &)> poolState;
    std::function<std::optional<quint64>(const QByteArray &)> deviceNumber;
    std::function<std::optional<QByteArray>(const QByteArrayList &)> tool = [](const QByteArrayList &) { return std::nullopt; };
    std::optional<DiskSpace> space = DiskSpace{1000, 100, 800};
    std::atomic<quint64> identity = 1;
    bool real = false; // Asks the real mounts.
    int results = 0;
    bool everMeasured = false;
    QList<quint64> lists; // Of every finding, in order.
    std::unique_ptr<DiskScanner> scanner;

    void start()
    {
        DiskSources sources;
        sources.deviceNumber = deviceNumber;
        sources.tool = tool;
        sources.poolState = poolState;
        sources.mountIdentity = [this](const QByteArray &) { return identity.load(); };
        if (!real) sources.space = [this](const QByteArray &path) -> std::optional<DiskSpace> {
            {
                const std::scoped_lock lock(mutex);
                asked << path;
            }
            if (wait)
                wait();
            const std::scoped_lock lock(mutex);
            return space;
        };
        scanner = std::make_unique<DiskScanner>([this](const DiskInventory &) { if (published) published(); }, paths, sources);
        scanner->setFound([this](const DiskFindings &findings) {
            const std::scoped_lock lock(mutex);
            if (check)
                check(findings);
            last = findings;
            lists << findings.list;
            ++results;
            for (const auto &[id, details] : findings.details)
                everMeasured |= details.volumes && !details.volumes->isEmpty() && details.volumes->front().space;
        });
    }
    DiskInventory typed() const
    {
        auto inventory = list();
        for (auto &disk : inventory.disks)
            readDiskType(disk, paths);
        return inventory;
    }
    void look(quint64 visit, const DiskInventory &inventory, const QList<DiskId> &shown,
              const std::map<DiskId, qint64> &finished = {}, bool temperature = false, quint64 mounts = 0, quint64 list = 0)
    {
        scanner->look({visit, mounts, list, inventory, shown, finished, temperature});
    }
    // This computer's / as the kernel numbers it, on a disk of the fixture.
    bool realRoot(const QString &device, const QByteArray &type)
    {
        const auto mounts = readDiskMounts();
        if (!mounts)
            return false;
        const auto root = std::find_if(mounts->crbegin(), mounts->crend(), [](const DiskMount &m) { return m.path == "/"; });
        if (root == mounts->crend())
            return false;
        real = true;
        mountinfo = QByteArray::number(root->id) + " 1 8:" + QByteArray::number(numbers.value(device)) + " / / rw - " + type + " /dev/x rw\n";
        write(u"proc/self/mountinfo"_s, mountinfo);
        return true;
    }
    static qint64 now()
    {
        timespec time{};
        ::clock_gettime(CLOCK_BOOTTIME, &time);
        return qint64(time.tv_sec) * 1000 + time.tv_nsec / 1000000;
    }
    QByteArrayList questions() { const std::scoped_lock lock(mutex); return asked; }
    DiskFindings found() { const std::scoped_lock lock(mutex); return last; }
    bool measured(const DiskId &id)
    {
        const auto findings = found();
        const auto details = findings.details.find(id);
        return details != findings.details.end() && details->second.volumes && !details->second.volumes->isEmpty()
            && details->second.volumes->front().space;
    }
};
}

// A scan that was stopped neither reports nor goes on, whenever the next one
// is asked for: a disk that has come since would have to wait for it.
void DiskDataTest::scannerRestarts_data()
{
    QTest::addColumn<int>("restart");
    QTest::newRow("never") << 0;
    QTest::newRow("while it waits") << 1;
    QTest::newRow("afterwards") << 2;
}

// main() may only tear anything down once no thread is left, with all it owned.
void DiskDataTest::detachedThreads()
{
    using namespace std::chrono_literals;
    QVERIFY(Detached::finished(5s)); // Those of the tests before.
    QElapsedTimer elapsed;
    QSemaphore started, go;
    std::atomic<bool> gone = false;
    // Slow to destroy: the thread is still busy then.
    std::shared_ptr<int> owned(new int(1), [&](int *value) { QThread::msleep(100); delete value; gone = true; });
    QVERIFY(Detached::start("ptm-test", [&, mine = std::move(owned)] {
        started.release();
        go.acquire();
    }));
    QVERIFY(started.tryAcquire(1, 5000));
    elapsed.start();
    QVERIFY(!Detached::finished(50ms));
    QVERIFY(elapsed.elapsed() >= 49);
    auto second = Detached::run("ptm-test", [] { return 7; });
    second.waitForFinished();
    QCOMPARE(second.result(), 7);
    QVERIFY(!Detached::finished(50ms));
    go.release();
    QVERIFY(Detached::finished(5s));
    QVERIFY(gone);

    // Also what libraries keep for the thread. Qt cleans up after all others (#737).
    static std::atomic<bool> cleaned;
    cleaned = false;
    pthread_key_t key;
    QCOMPARE(::pthread_key_create(&key, [](void *) { QThread::msleep(100); cleaned = true; }), 0);
    QVERIFY(Detached::start("ptm-test", [key] { ::pthread_setspecific(key, &cleaned); }));
    QVERIFY(Detached::finished(5s));
    QVERIFY(cleaned);
    ::pthread_key_delete(key);
}

// The thread for the disks is one of them (#716).
void DiskDataTest::scannerCounted()
{
    using namespace std::chrono_literals;
    QVERIFY(Detached::finished(5s));
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    auto gate = std::make_shared<std::pair<QSemaphore, QSemaphore>>();
    DiskSources sources;
    sources.queue = [gate](const QByteArray &, const char *) -> std::optional<QByteArray> {
        gate->first.release();
        gate->second.acquire();
        return "0";
    };
    auto scanner = std::make_unique<DiskScanner>([](const DiskInventory &) {}, f.paths, sources);
    scanner->scan();
    QVERIFY(gate->first.tryAcquire(1, 3000));
    scanner.reset();
    QVERIFY(!Detached::finished(50ms)); // Its disk doesn't answer.
    gate->second.release(100);
    QVERIFY(Detached::finished(5s));
    // One that only sleeps ends when it's told to.
    std::atomic<int> lists = 0;
    scanner = std::make_unique<DiskScanner>([&](const DiskInventory &) { ++lists; }, f.paths);
    scanner->scan();
    QTRY_VERIFY(lists > 0);
    scanner.reset();
    QVERIFY(Detached::finished(5s));
}

void DiskDataTest::scannerRestarts()
{
    QFETCH(int, restart);
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    QSemaphore started, go;
    std::mutex mutex;
    QByteArrayList reads;
    QList<DiskInventory> lists;
    std::atomic<int> held = 0;
    DiskSources sources;
    sources.queue = [&](const QByteArray &name, const char *file) -> std::optional<QByteArray> {
        {
            const std::scoped_lock lock(mutex);
            reads << name + ' ' + file;
        }
        if (held++ < 2) {
            started.release();
            go.tryAcquire(1, 5000);
        }
        return "0";
    };
    DiskScanner scanner([&](const DiskInventory &inventory) { const std::scoped_lock lock(mutex); lists << inventory; }, f.paths, sources);
    const auto release = qScopeGuard([&] { go.release(100); });
    scanner.scan();
    QVERIFY(started.tryAcquire(1, 3000)); // Waits for iostats of sda.
    {
        const std::scoped_lock lock(mutex);
        QVERIFY(lists.size() == 1 && !lists[0].disks[0].counting);
    }
    scanner.scan(); // One that waits its turn goes as well.
    scanner.stopScanning();
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    if (restart == 1)
        scanner.scan();
    go.release();
    if (restart != 1) {
        QTest::qWait(80);
        const std::scoped_lock lock(mutex);
        QCOMPARE(lists.size(), 1); // What it found doesn't count any more.
        QCOMPARE(reads.size(), 1);
    }
    if (restart == 0)
        return;
    if (restart == 2)
        scanner.scan();
    // The next read belongs to the new scan, which has listed both first.
    QVERIFY(started.tryAcquire(1, 3000));
    {
        const std::scoped_lock lock(mutex);
        QCOMPARE(reads, (QByteArrayList{"sda iostats", "sda iostats"}));
        QCOMPARE(lists.size(), 2);
        QCOMPARE(lists[1].disks.size(), 2);
    }
    go.release();
    QTRY_VERIFY([&] {
        const std::scoped_lock lock(mutex);
        return lists.last().disks.size() == 2 && lists.last().disks[1].type != DiskType::Unknown;
    }());
}

// Stopped while a disk keeps it waiting: the next one is left alone, and
// nothing is tried again until somebody asks.
void DiskDataTest::scannerStops()
{
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    QSemaphore started, go;
    std::mutex mutex;
    QByteArrayList reads;
    DiskInventory last;
    DiskSources sources;
    std::atomic<bool> hold = true;
    sources.queue = [&](const QByteArray &name, const char *file) -> std::optional<QByteArray> {
        {
            const std::scoped_lock lock(mutex);
            reads << name + ' ' + file;
        }
        if (hold.exchange(false)) {
            started.release();
            go.tryAcquire(1, 5000);
        }
        return "1";
    };
    const auto count = [&] { const std::scoped_lock lock(mutex); return reads.size(); };
    DiskScanner scanner([&](const DiskInventory &inventory) { const std::scoped_lock lock(mutex); last = inventory; }, f.paths, sources);
    scanner.scan();
    QVERIFY(started.tryAcquire(1, 3000));
    QElapsedTimer timer;
    timer.start();
    scanner.stopScanning();
    QVERIFY(timer.elapsed() < 500);
    go.release();
    QTest::qWait(1200); // The first retry would come after a second.
    QCOMPARE(count(), 1);
    scanner.scan();
    QTRY_COMPARE(count(), 5); // Both files of both disks.
    // Off and on again during a scan: one more, and it's complete.
    hold = true;
    scanner.scan();
    QVERIFY(started.tryAcquire(1, 3000));
    scanner.stopScanning();
    scanner.scan();
    go.release();
    // The one it was waiting for, and one per disk: their type is known by now.
    QTRY_COMPARE(count(), 8);
    QTest::qWait(60);
    QCOMPARE(count(), 8);
    {
        const std::scoped_lock lock(mutex);
        QCOMPARE(last.disks.size(), 2);
        QVERIFY(last.disks[0].counting && last.disks[1].counting);
        QCOMPARE(last.disks[1].type, DiskType::HardDisk);
    }
    // Waiting to try again: stopped, the thread only sleeps.
    f.sata(u"sdc"_s, u"0000:03:00.0"_s);
    f.set(u"sdc"_s, u"diskseq"_s, "?\n");
    auto before = count();
    scanner.scan();
    QTRY_COMPARE(count(), before + 4); // Once, and tried again after a second.
    QTest::qWait(60);
    scanner.stopScanning();
    timespec start{}, end{};
    ::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &start);
    QTest::qWait(1200);
    ::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &end);
    QCOMPARE(count(), before + 4);
    const auto used = (end.tv_sec - start.tv_sec) * 1000 + (end.tv_nsec - start.tv_nsec) / 1000000;
    QVERIFY2(used < 200, qPrintable(QString::number(used)));
}

namespace
{
// zfs-utils 2.4.5: a mirror with a cache and a spare device.
const QByteArray MirrorList =
    "tank\t2080374784\t315129344\t1765245440\t-\t-\t2\t15\t1.00\tONLINE\t-\n"
    "\tmirror-0\t2080374784\t315129344\t1765245440\t-\t-\t2\t15\t-\tONLINE\t-\n"
    "\t/dev/sda1\t2146435072\t-\t-\t-\t-\t-\t-\t-\tONLINE\t-\n"
    "\t/dev/sdb1\t2146435072\t-\t-\t-\t-\t-\t-\t-\tONLINE\t-\n"
    "cache                        -          -           -        -         -      -      -      -         -        -\n"
    "\t/dev/sdc1\t2146435072\t0\t2141715968\t-\t-\t0\t0\t-\tONLINE\t-\n"
    "spare                        -          -           -        -         -      -      -      -         -        -\n"
    "\t/dev/sdd1\t2146435072\t-\t-\t-\t-\t-\t-\t-\tAVAIL\t-\n";

struct PoolFixture : LookFixture {
    std::mutex toolMutex;
    std::optional<QByteArray> list = MirrorList, space = "315055616\t1631101440\t0\t24576\t0\n";
    QByteArrayList calls;

    PoolFixture()
    {
        real = true;
        for (int i = 0; i < 4; ++i) {
            const auto name = u"sd"_s + QChar(u'a' + i);
            sata(name, u"0000:0%1:00.0"_s.arg(i + 1));
            partition(name, name + u'1');
        }
        deviceNumber = [this](const QByteArray &path) {
            const auto number = numbers.value(QString::fromLatin1(path.sliced(5)));
            return number ? std::optional<quint64>(8ULL << 8 | quint64(number)) : std::nullopt;
        };
        tool = [this](const QByteArrayList &arguments) {
            const std::scoped_lock lock(toolMutex);
            calls << arguments.join(' ');
            return arguments[0] == "zpool" ? list : space;
        };
    }
    int count(const char *name) const
    {
        return int(std::ranges::count_if(calls, [&](const QByteArray &call) { return call.startsWith(name); }));
    }
    DiskSources pools() const
    {
        DiskSources sources;
        sources.deviceNumber = deviceNumber;
        sources.pool = [this](const QByteArray &name) { return list ? parseDiskPool(*list, name) : std::nullopt; };
        return sources;
    }
};
}

void DiskDataTest::poolNames()
{
    const auto name = [](const QByteArray &type, const QByteArray &source) { return diskPoolName({1, 1, 0, "/", "/x", type, source}); };
    QCOMPARE(name("zfs", "tank"), "tank");
    QCOMPARE(name("zfs", "rpool/ROOT/ubuntu"), "rpool");
    QCOMPARE(name("zfs", "tank/home@one"), "tank");
    QCOMPARE(name("zfs", "tank@one"), "tank");
    QCOMPARE(name("zfs", "my pool-1.2:3_4/x"), "my pool-1.2:3_4");
    QCOMPARE(name("ext4", "tank"), "");
    // Never an option for the tool, and nothing a pool can't be called.
    for (const auto *bad : {"", "/", "-v", "1tank", "ta\nnk", "tank;x", "/dev/sda1"})
        QCOMPARE(name("zfs", bad), "");
}

void DiskDataTest::poolLists()
{
    using List = QByteArrayList;
    auto pool = parseDiskPool(MirrorList, "tank");
    QVERIFY(pool && pool->complete);
    QCOMPARE(pool->devices, (List{"/dev/sda1", "/dev/sdb1", "/dev/sdc1"})); // Not the spare.
    // The path of a device that is gone can be another disk's by now.
    for (const auto *state : {"OFFLINE", "UNAVAIL", "FAULTED", "REMOVED"}) {
        auto text = MirrorList;
        const auto at = text.indexOf("ONLINE", text.indexOf("/dev/sdb1"));
        pool = parseDiskPool(text.replace(at, 6, state), "tank");
        QVERIFY(pool && !pool->complete);
        QCOMPARE(pool->devices, (List{"/dev/sda1", "/dev/sdc1"}));
    }
    auto text = MirrorList;
    pool = parseDiskPool(text.replace("/dev/sdb1", "16478203587352101021").replace("sda1\t2146435072\t-\t-\t-\t-\t-\t-\t-\tONLINE", "sda1\t2146435072\t-\t-\t-\t-\t-\t-\t-\tDEGRADED"), "tank");
    QVERIFY(pool && !pool->complete);
    QCOMPARE(pool->devices, (List{"/dev/sda1", "/dev/sdc1"}));
    // One that took over is in its group as well.
    text = MirrorList;
    pool = parseDiskPool(text.replace("cache ", "\t/dev/sdd1\t1\t-\t-\t-\t-\t-\t-\t-\tONLINE\t-\ncache "), "tank");
    QVERIFY(pool->devices.contains("/dev/sdd1"));
    text = MirrorList;
    pool = parseDiskPool(text.replace("cache ", "logs "), "tank");
    QCOMPARE(pool->devices.size(), 3);
    // Files are devices too, but nobody lists them.
    pool = parseDiskPool("f\t1\t1\t1\t-\t-\t5\t0\t1.00\tONLINE\t-\n\t/tmp/f/v1\t1\t1\t1\t-\t-\t5\t0\t-\tONLINE\t-\n", "f");
    QCOMPARE(pool->devices, List{"/tmp/f/v1"});
    for (const auto *bad : {"", "\n", "tank", "other\t1\n\t/dev/sda1\tONLINE\n", "tank\t1\n", "tank\t1\n\t/dev/sda1\tONLIN\n"})
        QVERIFY(!parseDiskPool(bad, "tank"));
}

void DiskDataTest::zfsPools()
{
    PoolFixture f;
    f.root();
    f.mount(u"0:50"_s, "/tank", "zfs", "tank");
    f.mount(u"0:51"_s, "/home", "zfs", "tank/home");
    f.mount(u"0:52"_s, "/tank/deep", "zfs", "tank/with\\040space");
    QCOMPARE(f.summary(f.pools()), QStringList{u"/home=sda,sdb,sdc"_s}); // All its datasets are one.
    const auto rule = [&] {
        auto inventory = f.typed();
        return diskSpaceRule(diskFilesystems(*readDiskMounts(f.paths), inventory, f.paths, f.pools()).front(), inventory);
    };
    QCOMPARE(rule(), DiskSpaceRule::Always);
    // ZFS doesn't wait for a device that it knows is gone.
    const auto online = *f.list;
    f.list->replace(f.list->indexOf("ONLINE", f.list->indexOf("/dev/sdb1")), 6, "UNAVAIL");
    QCOMPARE(f.summary(f.pools()), QStringList{u"/home=sda,sdc more"_s});
    QCOMPARE(rule(), DiskSpaceRule::Always);
    bool unplaced = false;
    diskFilesystems(*readDiskMounts(f.paths), f.typed(), f.paths, f.pools(), &unplaced);
    QVERIFY(unplaced); // That device may still be one of the disks.
    // A file, or a disk that isn't listed: nobody knows what is behind that.
    f.list = QByteArray(online).replace("/dev/sdb1", "/tmp/file");
    QCOMPARE(f.summary(f.pools()), QStringList{u"/home=sda,sdc incomplete"_s});
    QCOMPARE(rule(), DiskSpaceRule::Never);
    f.list = online;
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    QCOMPARE(rule(), DiskSpaceRule::WhenAwake);
    // Another pool is another filesystem.
    f.list = QByteArray(online).replace("tank", "boot").replace("mirror-0", "mirror-1");
    f.mount(u"0:53"_s, "/boot", "zfs", "boot/BOOT/x");
    QCOMPARE(f.summary(f.pools()), QStringList{u"/boot=sda,sdb,sdc"_s});
}

void DiskDataTest::zfsSystemDisk()
{
    PoolFixture f;
    f.mount(u"0:50"_s, "/", "zfs", "tank/ROOT/default");
    f.list = "tank\t1\t1\t1\t-\t-\t2\t15\t1.00\tONLINE\t-\n\t/dev/sdb1\t1\t-\t-\t-\t-\t-\t-\t-\tONLINE\t-\n";
    QList<DiskInventory> lists;
    std::mutex mutex;
    DiskSources sources;
    sources.deviceNumber = f.deviceNumber;
    sources.tool = f.tool;
    DiskScanner scanner([&](const DiskInventory &list) { const std::scoped_lock lock(mutex); lists << list; }, f.paths, sources);
    scanner.scan();
    const auto last = [&] { const std::scoped_lock lock(mutex); return lists.isEmpty() ? DiskInventory() : lists.last(); };
    QTRY_VERIFY(!last().disks.isEmpty() && last().disks.front().system == true);
    QCOMPARE(last().disks.front().kernelName, "sdb"); // And first in the list.
    QVERIFY(last().disks[1].system == false);
    {
        const std::scoped_lock lock(mutex);
        QVERIFY(lists.front().disks.front().system == true); // From the start, because it's selected first.
    }
    QTest::qWait(60);
    {
        const std::scoped_lock lock(f.toolMutex);
        QCOMPARE(f.calls, QByteArrayList{"zpool list -HvPLp tank"});
        // A device goes missing: no other disk can be ruled out any more.
        f.list->append("\t123456\t1\t-\t-\t-\t-\t-\t-\t-\tUNAVAIL\t-\n");
    }
    later = 31;
    scanner.scan();
    QTRY_VERIFY(!last().disks[1].system.has_value());
    QVERIFY(last().disks.front().system == true);
}

void DiskDataTest::zfsLooks()
{
    PoolFixture f;
    f.root();
    // Any real place will do, the tool gives the numbers.
    f.mount(u"0:50"_s, "/pool", "zfs", "tank");
    f.real = false;
    f.space = std::nullopt;
    f.start();
    const auto inventory = f.typed();
    const auto id = [&](int i) { return inventory.disks[i].id; };
    // No tool: only that something is there.
    {
        const std::scoped_lock lock(f.toolMutex);
        f.list.reset();
    }
    f.look(1, inventory, {id(0)});
    QTRY_COMPARE(f.found().visit, 1ULL);
    QTRY_VERIFY([&] { const std::scoped_lock lock(f.toolMutex); return f.count("zpool") == 1; }());
    QVERIFY(f.found().details.at(id(0)).unplaced && f.found().details.at(id(0)).volumes->isEmpty());
    {
        const std::scoped_lock lock(f.toolMutex);
        f.list = MirrorList;
    }
    f.look(2, inventory, {id(0)}); // Too early to ask again.
    QTRY_COMPARE(f.found().visit, 2ULL);
    QTest::qWait(40);
    QVERIFY(f.found().details.at(id(0)).unplaced);
    later = 31;
    f.look(3, inventory, {id(0)});
    QTRY_VERIFY(f.found().visit == 3 && !f.found().details.at(id(0)).unplaced);
    for (int i = 0; i < 3; ++i) {
        const auto details = f.found().details.at(id(i));
        QCOMPARE(details.volumes->size(), 1);
        QCOMPARE(details.volumes->front().disks.size(), 3);
        QCOMPARE(details.volumes->front().type, u"zfs"_s);
    }
    QVERIFY(f.found().details.at(id(3)).volumes->isEmpty()); // The spare.
    const std::scoped_lock lock(f.toolMutex);
    QCOMPARE(f.count("zpool"), 2);
}

// Another pool took over the name, or another disk the path (#499).
void DiskDataTest::zfsReplaced_data()
{
    QTest::addColumn<bool>("disks");
    QTest::addColumn<bool>("works");
    QTest::newRow("mounts, asked") << false << true;
    QTest::newRow("mounts, no answer") << false << false;
    QTest::newRow("disks, asked") << true << true;
    QTest::newRow("disks, no answer") << true << false;
}

void DiskDataTest::zfsReplaced()
{
    QFETCH(bool, disks);
    QFETCH(bool, works);
    const auto on = [](const char *device) {
        return QByteArray("tank\t1\t1\t1\t-\t-\t2\t15\t1.00\tONLINE\t-\n\t") + device + "\t1\t-\t-\t-\t-\t-\t-\t-\tONLINE\t-\n";
    };
    PoolFixture f;
    f.root();
    f.mount(u"0:50"_s, "/pool", "zfs", "tank");
    f.real = false;
    f.list = on("/dev/sda1");
    f.start();
    auto inventory = f.typed();
    const auto id = [&](int i) { return inventory.disks[i].id; };
    f.look(1, inventory, {id(0)});
    QTRY_VERIFY(f.measured(id(0)));
    // Everything that comes from now on is about the new state.
    const int before = [&] { const std::scoped_lock lock(f.mutex); return f.results; }();
    std::atomic<bool> wrong = false;
    f.check = [&, old = id(0)](const DiskFindings &findings) {
        const auto found = findings.details.find(old);
        if (findings.mounts == 1 && found != findings.details.end() && found->second.volumes && !found->second.volumes->isEmpty())
            wrong = true;
    };
    {
        const std::scoped_lock lock(f.toolMutex);
        f.list = works ? std::optional(on("/dev/sdb1")) : std::nullopt;
    }
    if (disks) {
        f.set(u"sdd"_s, u"diskseq"_s, "99\n");
        inventory = f.typed();
    } else {
        const auto at = f.mountinfo.indexOf(" 0:50 ");
        f.mountinfo.replace(at, 6, " 0:51 ");
        f.write(u"proc/self/mountinfo"_s, f.mountinfo);
    }
    f.look(1, inventory, {id(0), id(1)}, {}, false, 1);
    QTRY_VERIFY(f.found().mounts == 1 && f.results > before);
    if (works)
        QTRY_VERIFY(f.measured(id(1)));
    QTest::qWait(40);
    QVERIFY(!wrong); // Not even for a moment.
    const auto details = f.found().details.at(id(0));
    QVERIFY(details.volumes->isEmpty());
    QCOMPARE(details.unplaced, !works);
    QCOMPARE(f.measured(id(1)), works);
}

// Without any change it's asked twice a minute. No answer, no row.
void DiskDataTest::zfsPoolAge()
{
    PoolFixture f;
    f.root();
    f.mount(u"0:50"_s, "/pool", "zfs", "tank");
    f.real = false;
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    const auto asked = [&] { const std::scoped_lock lock(f.toolMutex); return f.count("zpool"); };
    f.look(1, inventory, {id});
    QTRY_VERIFY(f.measured(id));
    f.look(2, inventory, {id});
    QTRY_COMPARE(f.found().visit, 2ULL);
    QTest::qWait(40);
    QCOMPARE(asked(), 1);
    {
        const std::scoped_lock lock(f.toolMutex);
        f.list.reset();
    }
    later = 31;
    f.look(3, inventory, {id});
    QTRY_COMPARE(asked(), 2);
    QTRY_VERIFY(f.found().visit == 3 && f.found().details.at(id).unplaced);
    QVERIFY(f.found().details.at(id).volumes->isEmpty());
}

// The two numbers have to be from the same moment (#503). A made-up pool that
// can change between any two steps, and back again.
void DiskDataTest::zfsSpaceChanges()
{
    struct Pool {
        quint64 group = 7;
        bool writing = false, full = false, limited = true;
        int looks = 0; // As long as it still writes, however often it's looked at.
    } pool;
    int calls = 0;
    std::function<void(int call)> between = [](int) {};
    DiskSources sources;
    sources.poolState = [&](const QByteArray &) { return pool.writing || pool.looks-- > 0 ? std::nullopt : std::optional(pool.group); };
    sources.tool = [&](const QByteArrayList &arguments) {
        const quint64 free = pool.full ? 400 : 1600;
        const auto text = arguments.contains("-d") ? QByteArray::number(free) + "\t0\t0\t0\t0\n"
            : QByteArray::number(1900 - free) + '\t' + (pool.limited ? "40\t64\t24\t0\n" : QByteArray::number(free) + "\t0\t24\t0\n");
        between(++calls);
        return std::optional(text);
    };
    const auto change = [&](bool full) { pool.full = full; ++pool.group; };
    const auto read = [&](std::function<void(int)> step) {
        pool = {};
        calls = 0;
        between = std::move(step);
        return readDiskPoolSpace("tank", sources);
    };
    const DiskSpace empty{1900, 300, 1600}, full{1900, 1500, 400};
    QCOMPARE(read([](int) {}), empty);
    QCOMPARE(calls, 3);
    // Filled up after the first dataset answered: both numbers anew.
    QCOMPARE(read([&](int call) { if (call == 2) change(true); }), full);
    QCOMPARE(calls, 5);
    // Changed and changed back, so that the first dataset looks as before.
    QCOMPARE(read([&](int call) { if (call == 2) change(true); if (call == 3) change(false); }), empty);
    QCOMPARE(calls, 5);
    // Without rest there's no answer, never a mixed one.
    QVERIFY(!read([&](int call) { change(call % 2 == 0); }));
    QCOMPARE(calls, 5);
    // It's writing at the start, or still at the end. Then it waits a moment,
    // but not after the last attempt (#505).
    QCOMPARE(read([&](int call) { if (call == 1) pool.looks = 1; }), empty);
    QCOMPARE(calls, 3);
    QVERIFY(!read([&](int call) { pool.writing = call != 2; }));
    QElapsedTimer timer;
    timer.start();
    QVERIFY(!read([&](int) { pool.writing = true; }));
    QVERIFY2(timer.elapsed() >= 19 && timer.elapsed() < 38, qPrintable(QString::number(timer.elapsed())));
    QCOMPARE(calls, 1); // Nothing to ask as long as it writes.
    // The limit is gone by then.
    QCOMPARE(read([&](int call) { if (call == 1) pool.limited = false; }), empty);
    QCOMPARE(calls, 2);
    // It doesn't tell its state. Without a limit nobody needs that.
    sources.poolState = [](const QByteArray &) { return std::nullopt; };
    QVERIFY(!read([](int) {}));
    QCOMPARE(calls, 1);
    sources.tool = [](const QByteArrayList &) { return std::optional<QByteArray>("300\t1600\t0\t24\t0\n"); };
    QCOMPARE(readDiskPoolSpace("tank", sources), empty);
}

void DiskDataTest::zfsState()
{
    Fixture f;
    const QByteArray top = "20 0 0x01 100 12800 5023456789 73456789012\n"
                           "txg      birth            state ndirty       nread        nwritten     reads    writes   otime        qtime        wtime        stime       \n";
    const auto group = [](int number, const char *state) {
        return QByteArray::number(number).leftJustified(8) + ' ' + QByteArray("5023456789").leftJustified(16) + ' ' + QByteArray(state).leftJustified(5)
            + " 0            0            0            0        0        5119877456   1093         13120        0           \n";
    };
    const auto state = [&](const QByteArray &text) {
        f.write(u"proc/spl/kstat/zfs/my tank/txgs"_s, text);
        return readDiskPoolState("my tank", f.paths);
    };
    QVERIFY(!readDiskPoolState("my tank", f.paths));
    QCOMPARE(state(top + group(41, "C") + group(42, "C") + group(43, "O")), 42ULL);
    QCOMPARE(state(top + group(42, "C") + group(43, "W") + group(44, "O")), 42ULL); // Waits, not started.
    QCOMPARE(state(top + group(42, "C") + group(43, "Q") + group(44, "O")), 42ULL);
    QVERIFY(!state(top + group(42, "C") + group(43, "S") + group(44, "O")));
    QVERIFY(!state(top + group(42, "C"))); // Nothing says that the next one hasn't started.
    QVERIFY(!state(top + group(43, "O")));
    QVERIFY(!state(top) && !state("") && !state("42\n43\n")); // The history is turned off.
    QByteArray many = top;
    for (int i = 0; i < 500; ++i)
        many += group(i + 1, "C");
    QCOMPARE(state(many + group(501, "O")), 500ULL);
}

// Nobody wants it any more: not another question (#504).
void DiskDataTest::zfsSpaceStops()
{
    DiskMountWatch watch;
    const auto mounts = readDiskMounts({}, &watch);
    QVERIFY(mounts);
    // A real place, so it can be opened. Only the pool is made up.
    DiskFilesystem filesystem;
    const auto root = std::ranges::find(mounts->crbegin(), mounts->crend(), QByteArray("/"), &DiskMount::path);
    QVERIFY(root != mounts->crend());
    filesystem.mount = *root;
    filesystem.way = {root->id};
    filesystem.pool = "tank";
    // Not a look at its state either (#506). Every question counts: the first
    // dataset, state, first dataset, dataset below, state.
    for (int stop = 0; stop <= 5; ++stop) {
        int calls = 0;
        DiskSources sources;
        sources.poolState = [&](const QByteArray &) { ++calls; return 7; };
        sources.tool = [&](const QByteArrayList &arguments) {
            ++calls;
            return std::optional<QByteArray>(arguments.contains("-d") ? "1600\t0\t0\t0\t0\n" : "300\t40\t64\t24\t0\n");
        };
        const auto space = readDiskSpace(filesystem, watch, [&](quint64) { return calls < stop; }, sources);
        QCOMPARE(calls, stop);
        QCOMPARE(space.space.has_value(), stop == 5);
    }
    // While the pool writes it waits once, and the disks are only checked before
    // something is read (#509).
    int checks = 0, looks = 0;
    std::vector<std::chrono::milliseconds> pauses;
    DiskSources writing;
    writing.poolState = [&](const QByteArray &) { ++looks; return std::nullopt; };
    writing.pause = [&](std::chrono::milliseconds time) { pauses.push_back(time); };
    writing.tool = [](const QByteArrayList &) { return std::optional<QByteArray>("300\t40\t64\t24\t0\n"); };
    QVERIFY(!readDiskSpace(filesystem, watch, [&](quint64) { ++checks; return true; }, writing).space);
    QCOMPARE(pauses, std::vector{20ms});
    QCOMPARE(looks, 2);
    QCOMPARE(checks, 3);
    // Something is mounted while the tool runs: the name can be another pool's
    // by now. A closed pipe stands for the event.
    for (const bool limited : {false, true}) {
        for (int at = 1; at <= (limited ? 3 : 1); ++at) {
            int ends[2], calls = 0;
            QCOMPARE(::pipe2(ends, O_CLOEXEC), 0);
            DiskMountWatch mounted(ends[0]);
            DiskSources sources;
            sources.poolState = [](const QByteArray &) { return 7; };
            sources.tool = [&](const QByteArrayList &arguments) {
                if (++calls == at)
                    ::close(ends[1]);
                return std::optional<QByteArray>(arguments.contains("-d") ? "1600\t0\t0\t0\t0\n" : limited ? "300\t40\t64\t24\t0\n" : "300\t1600\t0\t24\t0\n");
            };
            const auto answer = readDiskSpace(filesystem, mounted, {}, sources);
            QCOMPARE(calls, at);
            QVERIFY(!answer.space && answer.replaced);
        }
    }
}

// The scan thread has other work as soon as nobody wants the answer, before the
// pause or in the middle of it (#508).
void DiskDataTest::zfsPauseEnds_data()
{
    QTest::addColumn<QString>("what");
    QTest::addColumn<int>("after");
    for (const auto *what : {"look", "stop", "mounts"}) {
        QTest::addRow("%s, before", what) << QString::fromLatin1(what) << 0;
        QTest::addRow("%s, during", what) << QString::fromLatin1(what) << 5;
    }
    QTest::newRow("nothing") << QString() << 0;
}

void DiskDataTest::zfsPauseEnds()
{
    QFETCH(QString, what);
    QFETCH(int, after);
    const auto real = readDiskMounts();
    QVERIFY(real);
    const auto root = std::ranges::find(real->crbegin(), real->crend(), QByteArray("/"), &DiskMount::path);
    QVERIFY(root != real->crend());
    PoolFixture f;
    f.mountId = root->id - 1; // The real /, so it can be opened, with a made-up pool.
    f.mount(u"0:50"_s, "/", "zfs", "tank");
    f.space = "300\t40\t64\t24\t0\n";
    QSemaphore looked, go, scanned;
    std::atomic<bool> first = false;
    f.poolState = [&](const QByteArray &) -> std::optional<quint64> {
        if (first.exchange(false)) {
            looked.release();
            go.tryAcquire(1, 5000);
        }
        return {}; // It's being written.
    };
    f.published = [&] { scanned.release(); };
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    qint64 best = 1000; // Of several, because the thread can be kept waiting.
    for (quint64 n = 1; n <= 5; ++n) {
        const auto change = [&] {
            if (what == u"look")
                f.look(2 * n + 1, inventory, {id});
            else if (what == u"stop")
                f.scanner->stopLooking();
            else if (what == u"mounts")
                f.scanner->mountsChanged(n);
        };
        first = true;
        f.look(2 * n, inventory, {id});
        QVERIFY(looked.tryAcquire(1, 5000));
        // The next piece of work for the thread: a disk that has another size.
        f.set(u"sdd"_s, u"size"_s, QByteArray::number(2000 + 8 * n) + '\n');
        f.scanner->scan();
        if (after == 0)
            change();
        QElapsedTimer timer;
        timer.start();
        go.release();
        if (after) {
            QThread::msleep(ulong(after));
            change();
        }
        QVERIFY(scanned.tryAcquire(1, 5000));
        best = std::min(best, timer.elapsed());
        QTest::qWait(60); // Its reads of the disks, and the look that came last.
        while (scanned.tryAcquire()) { }
    }
    QVERIFY2(what.isEmpty() ? best >= 19 : best < 17, qPrintable(QString::number(best)));
}

// Containers can have thousands (#502). One of them can still be the only one
// that isn't covered (#495).
void DiskDataTest::zfsManyDatasets()
{
    PoolFixture f;
    f.root();
    for (int i = 0; i < 50; ++i)
        f.mount(u"0:%1"_s.arg(50 + i), "/pool/" + QByteArray::number(i), "zfs", "tank/" + QByteArray::number(i));
    const int last = f.mount(u"0:101"_s, "/somewhere/else", "zfs", "tank/last");
    f.mount(u"0:9"_s, "/pool", "tmpfs", "t");
    auto sources = f.pools();
    int resolved = 0, asked = 0;
    sources.deviceNumber = [&](const QByteArray &path) { ++resolved; return f.deviceNumber(path); };
    sources.pool = [&, pool = sources.pool](const QByteArray &name) { ++asked; return pool(name); };
    const auto list = diskFilesystems(*readDiskMounts(f.paths), f.typed(), f.paths, sources);
    QCOMPARE(list.size(), 1);
    QVERIFY(list.front().reachable && list.front().mount.id == last);
    QCOMPARE(resolved, 3);
    QCOMPARE(asked, 1);
}

void DiskDataTest::zfsSpace_data()
{
    QTest::addColumn<QByteArray>("first"); // used, available, refquota, referenced, usedbyrefreservation
    QTest::addColumn<QByteArray>("children"); // available, quota, refquota, reservation, refreservation
    QTest::addColumn<bool>("known");
    QTest::addColumn<quint64>("available");
    QTest::addColumn<int>("calls");
    const QByteArray none;
    QTest::newRow("plain") << QByteArray("300\t1600\t0\t24\t0\n") << none << true << 1600ULL << 1;
    QTest::newRow("old pool") << QByteArray("300\t1600\t0\t24\t-\n") << none << true << 1600ULL << 1;
    QTest::newRow("its own reservation") << QByteArray("500\t1600\t0\t24\t200\n") << none << true << 1400ULL << 1;
    QTest::newRow("refquota far away") << QByteArray("300\t1600\t5000\t24\t0\n") << none << true << 1600ULL << 1;
    // Children with limits of their own, or a reservation on top, don't tell.
    const QByteArray children = "40\t40\t0\t0\t0\n40\t0\t64\t0\t0\n1800\t0\t0\t200\t0\n1700\t0\t0\t0\t100\n";
    QTest::newRow("refquota") << QByteArray("300\t40\t64\t24\t0\n") << "40\t0\t64\t24\t0\n" + children + "1600\t0\t0\t0\t0\n" << true << 1600ULL << 3;
    QTest::newRow("over its refquota") << QByteArray("300\t0\t64\t70\t0\n") << QByteArray("1600\t0\t0\t0\t0\n") << true << 1600ULL << 3;
    QTest::newRow("refquota, nobody else") << QByteArray("300\t40\t64\t24\t0\n") << "40\t0\t64\t24\t0\n" + children << false << 0ULL << 3;
    QTest::newRow("refquota, no second answer") << QByteArray("300\t40\t64\t24\t0\n") << none << false << 0ULL << 3;
    for (const auto *bad : {"", "\n", "1\t2", "x\t1\t0\t0\t0", "1\t2\t0\t0\t0\t5", "-1\t5\t0\t0\t0", "18446744073709551615\t1\t0\t0\t0", "1\t2\t0\t0\t0\n1\t2\t0\t0\t0\n"})
        QTest::addRow("bad: %s", QByteArray(bad).toPercentEncoding().constData()) << QByteArray(bad) << none << false << 0ULL << 1;
}

void DiskDataTest::zfsSpace()
{
    QFETCH(QByteArray, first);
    QFETCH(QByteArray, children);
    QFETCH(bool, known);
    QFETCH(quint64, available);
    int calls = 0;
    DiskSources sources;
    sources.poolState = [](const QByteArray &) { return 7; };
    sources.tool = [&](const QByteArrayList &arguments) {
        ++calls;
        if (arguments.last() != "tank" || arguments[0] != "zfs")
            return std::optional<QByteArray>();
        return std::optional(arguments.contains("-d") ? children : first);
    };
    const auto space = readDiskPoolSpace("tank", sources);
    QCOMPARE(space.has_value(), known);
    QTEST(calls, "calls");
    if (known) {
        const quint64 used = first.first(first.indexOf('\t')).toULongLong();
        QCOMPARE(*space, (DiskSpace{used + available, used, available}));
    }
}

// The log is on an SSD and idles. Only the disks with a motor have to be awake.
void DiskDataTest::zfsLooksWhenAwake()
{
    PoolFixture f;
    f.root();
    f.mount(u"0:50"_s, "/pool", "zfs", "tank");
    f.real = false;
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.set(u"sdb"_s, u"queue/rotational"_s, "1\n");
    f.start();
    const auto inventory = f.typed();
    const auto id = [&](int i) { return inventory.disks[i].id; };
    timespec time{};
    ::clock_gettime(CLOCK_BOOTTIME, &time);
    const qint64 now = qint64(time.tv_sec) * 1000 + time.tv_nsec / 1000000;
    const auto measured = [&] {
        const auto details = f.found().details;
        const auto found = details.find(id(0));
        return found != details.end() && found->second.volumes && !found->second.volumes->isEmpty() && found->second.volumes->front().space;
    };
    f.look(1, inventory, {id(0)}, {{id(0), now}});
    QTRY_VERIFY(f.found().visit == 1 && !f.found().details.at(id(0)).unplaced);
    QTest::qWait(40);
    QVERIFY(!measured());
    f.look(2, inventory, {id(0)}, {{id(0), now}, {id(1), now}});
    QTRY_VERIFY(measured());
}

void DiskDataTest::bcachefsMembers_data()
{
    QTest::addColumn<QString>("device");
    QTest::newRow("up to 6.17") << u"sda1"_s; // The number of its first device.
    QTest::newRow("1.40") << u"0:50"_s; // Its own.
}

void DiskDataTest::bcachefsMembers()
{
    QFETCH(QString, device);
    PoolFixture f;
    f.root();
    f.mount(device, "/pool", "bcachefs", "/dev/sda1:/dev/sdb1");
    const auto folder = u"sys/fs/bcachefs/7c5a5a3e-0000-0000-0000-000000000000/"_s;
    const auto member = [&](int number, const QString &part) {
        QDir().mkpath(f.path(folder + u"dev-%1"_s.arg(number)));
        QVERIFY(QFile::link(QFileInfo(f.path(u"sys/dev/block/8:%1"_s.arg(f.numbers.value(part)))).canonicalFilePath(),
                            f.path(folder + u"dev-%1/block"_s.arg(number))));
    };
    QDir().mkpath(f.path(folder + u"internal"_s));
    member(0, u"sda1"_s);
    member(1, u"sdb1"_s);
    QCOMPARE(f.summary(f.pools()), QStringList{u"/pool=sda,sdb"_s});
    const auto rule = [&] {
        const auto inventory = f.typed();
        bool unplaced = false;
        const auto list = diskFilesystems(*readDiskMounts(f.paths), inventory, f.paths, f.pools(), &unplaced);
        return std::pair(diskSpaceRule(list.front(), inventory), unplaced);
    };
    QCOMPARE(rule(), std::pair(DiskSpaceRule::Always, false));
    // One was pulled out: its folder stays.
    QVERIFY(QFile::remove(f.path(folder + u"dev-1/block"_s)));
    QCOMPARE(f.summary(f.pools()), QStringList{u"/pool=sda incomplete"_s});
    QCOMPARE(rule(), std::pair(DiskSpaceRule::Never, true)); // It may be one of the other disks.
    // Names with colons.
    f.deviceNumber = [number = f.deviceNumber](const QByteArray &path) {
        return path == "/dev/disk/by-path/pci-0000:02:00.0" ? number("/dev/sdb1") : path.contains(':') ? std::nullopt : number(path);
    };
    f.mount(u"0:51"_s, "/other", "bcachefs", "/dev/disk/by-path/pci-0000:02:00.0:/dev/sdd1");
    QVERIFY(f.summary(f.pools()).contains(u"/other=sdb more"_s)); // Not in sysfs, so there may be others.
}

void DiskDataTest::diskTools()
{
    QCOMPARE(runDiskTool({"echo", "a b", "c"}), "a b c\n");
    QCOMPARE(runDiskTool({"env"}), "LC_ALL=C\n");
    QVERIFY(!runDiskTool({"false"}) && !runDiskTool({"no-such-tool"}) && !runDiskTool({}));
    QVERIFY(!runDiskTool({"sh", "-c", "echo half; exit 3"}));
    QVERIFY(!runDiskTool({"yes"})); // Without end.
    QVERIFY(!runDiskTool({"sh", "-c", "exec >&-; exec sleep 20"})); // Closed its output and stays.
    QElapsedTimer timer;
    timer.start();
    QVERIFY(!runDiskTool({"sleep", "20"}));
    QVERIFY2(timer.elapsed() >= 2900 && timer.elapsed() < 4000, qPrintable(QString::number(timer.elapsed())));
    QCOMPARE(runDiskTool({"echo"}), "\n"); // And it goes on.
    const int root = ::open("/", O_PATH | O_CLOEXEC);
    struct statvfs expected{};
    QCOMPARE(::statvfs("/", &expected), 0);
    const auto text = runDiskTool({"stat", "-f", "-c", "%S %b", "/proc/self/fd/0"}, root, "stat");
    ::close(root);
    QCOMPARE(text, QByteArray::number(quint64(expected.f_frsize)) + ' ' + QByteArray::number(quint64(expected.f_blocks)) + '\n');
    QVERIFY(::waitpid(-1, nullptr, WNOHANG) < 0 && errno == ECHILD); // Nobody is left behind.
}

void DiskDataTest::unplacedPools()
{
    QFETCH(QByteArray, type);
    QFETCH(QByteArray, source);
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.partition(u"sda"_s, u"sda1"_s);
    DiskSources sources;
    sources.deviceNumber = f.deviceNumber = [&](const QByteArray &path) {
        return path == "/dev/sda1" && type != "x" && source == path ? std::optional<quint64>(8ULL << 8 | quint64(f.numbers.value(u"sda1"_s))) : std::nullopt;
    };
    f.root();
    f.mount(u"0:50"_s, "/pool", type, source);
    bool unplaced = false;
    const auto filesystems = diskFilesystems(*readDiskMounts(f.paths), f.list(), f.paths, sources, &unplaced);
    QTEST(unplaced, "unplaced");
    QCOMPARE(filesystems.size(), source == "/dev/sda1" ? 1 : 0);
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_COMPARE(f.found().visit, 1ULL);
    const auto details = f.found().details.at(id);
    QVERIFY(details.volumes);
    QTEST(details.unplaced, "unplaced");
}

void DiskDataTest::looks()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.partition(u"sda"_s, u"sda1"_s, 10);
    f.partition(u"sda"_s, u"sda2"_s, 5000);
    f.root();
    f.mount(u"sda1"_s, "/a", "ext4");
    f.mount(u"sda2"_s, "/big", "ext4");
    f.mount(u"sdb"_s, "/run/media/someone/1A2B-3C4D", "udf");
    f.start();
    const auto inventory = f.typed();
    const auto a = inventory.disks[0].id, b = inventory.disks[1].id;
    f.look(1, inventory, {a});
    QTRY_VERIFY(f.measured(a));
    auto found = f.found();
    QCOMPARE(found.visit, 1ULL);
    QCOMPARE(found.details.at(a).mainMount, u"/big"_s); // The biggest, not the first or shortest.
    QCOMPARE(found.details.at(a).volumes->size(), 2);
    QCOMPARE(found.details.at(a).fullest()->percent(), 12);
    // The other disk isn't on screen: its names are there, and nobody asked it.
    QCOMPARE(found.details.at(b).volumes->size(), 1);
    QCOMPARE(found.details.at(b).volumes->front().name, QString());
    QTRY_COMPARE(f.questions(), (QByteArrayList{"/a", "/big"}));
    f.look(2, inventory, {a, b}); // Nobody has checked udf, so it's never asked.
    QTRY_COMPARE(f.questions().size(), 4);
    QTRY_COMPARE(f.found().visit, 2ULL);
    QVERIFY(!f.measured(b));
    // Gone from the mount list: gone from the page.
    f.mountinfo.clear();
    f.places.clear();
    f.root();
    f.mount(u"sda2"_s, "/big", "ext4");
    f.look(2, inventory, {a, b});
    QTRY_COMPARE(f.found().details.at(a).volumes->size(), 1);
    QTRY_VERIFY(f.found().details.at(b).volumes->isEmpty());
    // The list can't be read: unknown, not "not mounted".
    QVERIFY(QFile::remove(f.path(u"proc/self/mountinfo"_s)));
    f.look(3, inventory, {a});
    QTRY_VERIFY(!f.found().details.at(a).volumes);
}

// Another disk's filesystem, and one that's partly on a server.
// Several that take their time, or never answer. The others don't wait for
// them, and they take turns (#512).
void DiskDataTest::looksSlow()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    for (int i = 0; i < 9; ++i)
        f.partition(u"sda"_s, u"sda%1"_s.arg(i + 1));
    for (int i = 0; i < 8; ++i)
        f.mount(u"sda%1"_s.arg(i + 1), "/a" + QByteArray::number(i), "fuseblk");
    f.mount(u"sda9"_s, "/z", "ext4");
    std::atomic<int> seconds = 0; // How long each of the others takes.
    f.wait = [&] {
        if (f.questions().last() != "/z")
            later += seconds;
    };
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    quint64 list = 0;
    const auto look = [&] {
        {
            const std::scoped_lock lock(f.mutex);
            f.asked.clear();
        }
        f.look(1, inventory, {id}, {}, false, 0, ++list);
        QTest::qWait(150);
        return f.questions();
    };
    const auto names = [](std::initializer_list<int> numbers) {
        QByteArrayList result{"/z"};
        for (const int n : numbers)
            result << "/a" + QByteArray::number(n);
        return result;
    };
    QCOMPARE(look(), names({0, 1, 2, 3, 4, 5, 6, 7})); // The kernel's own first, although it's the last one.
    seconds = 2;
    QCOMPARE(look(), names({0, 1, 2, 3, 4, 5, 6, 7})); // Nobody knew.
    // From now on for five seconds, the oldest first.
    QCOMPARE(look(), names({0, 1, 2}));
    QCOMPARE(look(), names({3, 4, 5}));
    QCOMPARE(look(), names({6, 7, 0}));
    // Two that waited for more than 20 s: only the older one goes before those
    // that are fast, the other one starts off the slow ones.
    seconds = 0;
    look();
    look();
    f.wait = [&] {
        const auto last = f.questions().last();
        if (last == "/a5" || last == "/a2")
            later += seconds;
    };
    seconds = 2;
    look();
    seconds = 0;
    later += 25;
    const auto two = look();
    QCOMPARE(two.size(), 9);
    QCOMPARE(two.first(1) + two.last(1), (QByteArrayList{"/z", two.contains("/a2") && two[1] == "/a2" ? "/a5" : "/a2"}));
    QVERIFY(two[1] == "/a2" || two[1] == "/a5");
    // Fast again: all of them in every look, as soon as they had their turn.
    seconds = 0;
    look();
    auto all = look();
    QCOMPARE(all.front(), "/z");
    std::ranges::sort(all);
    QCOMPARE(all, (QByteArrayList{"/a0", "/a1", "/a2", "/a3", "/a4", "/a5", "/a6", "/a7", "/z"}));
}

// Every disk is checked once, right before it's asked, whatever the order and
// whether it's overdue or sleeps (#521, #522, #526).
void DiskDataTest::looksChecks_data()
{
    QTest::addColumn<bool>("firstOlder");
    QTest::addColumn<int>("sleeps");
    QTest::newRow("oldest first") << true << -1;
    QTest::newRow("oldest last") << false << -1;
    QTest::newRow("oldest sleeps") << true << 0;
    QTest::newRow("oldest sleeps, last") << false << 1;
    QTest::newRow("the other sleeps") << true << 1;
}

void DiskDataTest::looksChecks()
{
    QFETCH(bool, firstOlder);
    QFETCH(int, sleeps);
    LookFixture f;
    f.root();
    QStringList status;
    for (int i = 0; i < 2; ++i) {
        const auto name = u"sd"_s + QChar(u'a' + i), slot = u"0000:0%1:00.0"_s.arg(i + 1);
        f.sata(name, slot);
        f.mount(name, "/a" + QByteArray::number(i), "fuseblk");
        status << u"sys/devices/pci0000:00/%1/power/runtime_status"_s.arg(slot);
        f.write(status[i], "active\n");
    }
    std::atomic<int> lag = 1300;
    f.wait = [&] { laterMs += lag; };
    f.start();
    const auto inventory = f.typed();
    const QList ids{inventory.disks[0].id, inventory.disks[1].id};
    // One after the other, so one of them has waited longer.
    for (const int i : {firstOlder ? 0 : 1, firstOlder ? 1 : 0}) {
        const auto before = f.questions().size();
        f.look(quint64(i + 1), inventory, {ids[i]});
        QTRY_COMPARE(f.questions().size(), before + 1);
        QTest::qWait(50);
    }
    lag = 0;
    laterMs += 25000;
    if (sleeps >= 0)
        f.write(status[sleeps], "suspended\n");
    std::array<std::atomic<int>, 2> checks{};
    setReadHook([&](const QByteArray &path) {
        for (int i = 0; i < 2; ++i)
            checks[size_t(i)] += path.endsWith(QFile::encodeName(status[i]));
    });
    const auto before = f.questions().size();
    f.look(9, inventory, ids);
    QTRY_COMPARE(f.found().visit, 9ULL);
    QTest::qWait(100);
    setReadHook({});
    const auto questions = f.questions().sliced(before);
    if (sleeps < 0)
        QCOMPARE(questions, firstOlder ? (QByteArrayList{"/a0", "/a1"}) : (QByteArrayList{"/a1", "/a0"}));
    else
        QCOMPARE(questions, QByteArrayList{sleeps ? "/a0" : "/a1"});
    for (int i = 0; i < 2; ++i)
        QCOMPARE(checks[size_t(i)].load(), 1);
}

// Six that are just not slow use up the time in every look. The one that was
// slow gets its turn all the same (#516).
void DiskDataTest::looksOverdue_data()
{
    QTest::addColumn<bool>("other");
    QTest::addColumn<bool>("sleeps");
    QTest::newRow("one disk") << false << false;
    // Another slow one waits even longer, and can't be asked (#519).
    QTest::newRow("another disk was shown before") << true << false;
    QTest::newRow("another disk sleeps") << true << true;
}

void DiskDataTest::looksOverdue()
{
    QFETCH(bool, other);
    QFETCH(bool, sleeps);
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.partition(u"sdb"_s, u"sdb1"_s);
    f.root();
    for (int i = 0; i < 7; ++i) {
        f.partition(u"sda"_s, u"sda%1"_s.arg(i + 1));
        f.mount(u"sda%1"_s.arg(i + 1), "/a" + QByteArray::number(i), "fuseblk");
    }
    if (other)
        f.mount(u"sdb1"_s, "/other", "fuseblk");
    std::atomic<int> last = 3000;
    f.wait = [&] {
        const auto question = f.questions().last();
        laterMs += question == "/a6" ? last.load() : question == "/other" ? 1300 : 870;
    };
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id, second = inventory.disks.back().id;
    if (other) {
        f.look(1, inventory, {second});
        QTRY_COMPARE(f.questions(), QByteArrayList{"/other"});
        QTest::qWait(50);
        laterMs += 10000;
        if (sleeps)
            f.write(u"sys/devices/pci0000:00/0000:02:00.0/power/runtime_status"_s, "suspended\n");
    }
    const quint64 visit = other ? 2 : 1;
    const auto shown = sleeps ? QList{id, second} : QList{id};
    QByteArrayList firsts;
    int asked = 0;
    for (quint64 list = 1; list <= 6; ++list) {
        {
            const std::scoped_lock lock(f.mutex);
            f.asked.clear();
        }
        const int start = laterMs;
        f.look(visit, inventory, shown, {}, false, 0, list);
        QTest::qWait(150);
        const auto questions = f.questions();
        QCOMPARE(questions.count("/a0"), 1); // And the others still get theirs.
        QCOMPARE(questions.count("/a5"), 1);
        asked += questions.contains("/a6");
        QVERIFY(!questions.contains("/other"));
        if (list > 1 && questions.contains("/a6"))
            firsts << questions.first();
        laterMs += std::max(0, 10000 - (laterMs - start));
    }
    QCOMPARE(firsts, QByteArrayList({"/a6", "/a6"})); // Every third time while it's slow.
    QCOMPARE(asked, 3);
    last = 0;
    for (quint64 list = 7; list <= 10; ++list) {
        f.look(visit, inventory, shown, {}, false, 0, list);
        QTest::qWait(150);
        laterMs += 10000;
    }
    const std::scoped_lock lock(f.mutex);
    QVERIFY(f.asked.count("/a6") >= 2); // One of the others again.
}

// The system has no thread or process left (#515). A tool that is stuck then
// needs a real FUSE server: tools/pools-vm/ntfs-hangs.sh.
void DiskDataTest::diskToolsWithoutThreads()
{
    const pid_t app = ::fork();
    QVERIFY(app >= 0);
    if (app == 0) {
        rlimit none{1, 1};
        if (::setrlimit(RLIMIT_NPROC, &none) != 0)
            ::_exit(77);
        if (const pid_t another = ::fork(); another >= 0) { // As root there is no limit (#520).
            if (another > 0)
                ::waitpid(another, nullptr, 0);
            ::_exit(77);
        }
        DiskScanner scanner([](const DiskInventory &) {});
        scanner.scan(); // No thread for it either.
        ::_exit(runDiskTool({"true"}) ? 3 : 0);
    }
    int status = 0;
    QCOMPARE(::waitpid(app, &status, 0), app);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 77)
        QSKIP("The number of processes can't be limited here.");
    QVERIFY(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

void DiskDataTest::looksOnlyAsked()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.disk(u"sdz"_s, {u"platform@platform"_s, u"host7"_s, u"session1"_s, u"scsi@7:0:0:0"_s});
    f.number(f.canonical(u"sys/block/sdz"_s));
    f.stack(u"dm-0"_s, {u"sda"_s, u"sdz"_s});
    f.root();
    f.mount(u"dm-0"_s, "/partly", "ext4");
    f.mount(u"sda"_s, "/shown", "ext4");
    f.mount(u"sdb"_s, "/other", "ext4");
    f.start();
    const auto inventory = f.typed();
    const auto a = inventory.disks[0].id;
    f.look(1, inventory, {a});
    QTRY_COMPARE(f.questions(), QByteArrayList{"/shown"});
    QTest::qWait(60);
    QCOMPARE(f.questions(), QByteArrayList{"/shown"});
    const auto volumes = *f.found().details.at(a).volumes;
    QCOMPARE(volumes.size(), 2); // Listed all the same.
    QVERIFY(volumes[0].moreDisks && !volumes[0].space && volumes[1].space);
}

// What a cancelled call found must not turn up later.
void DiskDataTest::looksLate_data()
{
    QTest::addColumn<int>("change");
    QTest::newRow("visit") << 0;
    QTest::newRow("mounts") << 1;
    QTest::newRow("disk") << 2;
}

void DiskDataTest::looksLate()
{
    QFETCH(int, change);
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/a", "ext4");
    f.space = DiskSpace{100, 73, 27};
    std::mutex gates[2];
    std::unique_lock first(gates[0]), second(gates[1]);
    std::atomic<int> waiting = 0;
    f.wait = [&] { const int call = waiting++; const std::scoped_lock lock(gates[std::min(call, 1)]); };
    f.start();
    auto inventory = f.typed();
    auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_COMPARE(waiting.load(), 1);
    if (change == 1)
        f.scanner->mountsChanged(1);
    if (change == 2) {
        f.set(u"sda"_s, u"diskseq"_s, "123\n"); // Another card in the same reader.
        inventory = f.typed();
        id = inventory.disks.front().id;
    }
    f.look(change == 0 ? 2 : 1, inventory, {id}, {}, false, change == 1);
    first.unlock();
    QTRY_COMPARE(waiting.load(), 2);
    // The new call is still out: a name, and no number.
    QTRY_VERIFY(f.found().details.contains(id));
    QTest::qWait(40);
    QVERIFY(f.found().details.at(id).volumes->size() == 1 && !f.measured(id));
    {
        const std::scoped_lock lock(f.mutex);
        f.space.reset();
    }
    second.unlock(); // It fails, and the old answer still doesn't step in.
    QTest::qWait(60);
    QVERIFY(!f.measured(id));
}

// The event comes at once, the new look only after a burst has ended.
void DiskDataTest::looksBetween()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/a", "ext4");
    QSemaphore started, go;
    f.wait = [&] { started.release(); go.tryAcquire(1, 5000); };
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QVERIFY(QTest::qWaitFor([&] { return started.tryAcquire(); }, 3000));
    f.scanner->mountsChanged(1);
    go.release();
    QTest::qWait(60); // The answer is in, and nobody has looked again.
    QVERIFY(!f.measured(id));
    {
        const std::scoped_lock lock(f.mutex);
        f.space.reset();
    }
    f.look(1, inventory, {id}, {}, false, 1);
    QVERIFY(QTest::qWaitFor([&] { return started.tryAcquire(); }, 3000));
    go.release();
    QTRY_COMPARE(f.found().mounts, 1ULL);
    QTest::qWait(40);
    QVERIFY(!f.measured(id));
}

namespace
{
// Holds the scan thread right after one of its reads.
struct Hold {
    QSemaphore reached, go;
    std::atomic<int> left;
    // The nth read from now on whose path contains the text.
    explicit Hold(const QByteArray &text, int nth = 1) : left(nth)
    {
        setReadHook([this, text](const QByteArray &path) {
            if (path.contains(text) && --left == 0) {
                reached.release();
                go.tryAcquire(1, 5000);
            }
        });
    }
    ~Hold()
    {
        go.release();
        setReadHook({});
    }
    bool wait(int ms = 3000) { return QTest::qWaitFor([this] { return reached.tryAcquire(); }, ms); }
};
}

// The page changes while the last checks after the answer are under way.
void DiskDataTest::looksLateCheck_data()
{
    QTest::addColumn<bool>("mounts");
    QTest::newRow("visit") << false;
    QTest::newRow("mounts") << true;
}

void DiskDataTest::looksLateCheck()
{
    QFETCH(bool, mounts);
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/a", "ext4");
    Hold hold("diskseq", 1000000);
    f.wait = [&, first = true]() mutable {
        if (std::exchange(first, false))
            hold.left = 1; // The next one, after the answer.
    };
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_COMPARE(f.questions().size(), 1);
    QVERIFY(hold.wait());
    {
        const std::scoped_lock lock(f.mutex);
        f.space.reset();
    }
    if (mounts) {
        f.scanner->mountsChanged(1);
        f.look(1, inventory, {id}, {}, false, 1);
    } else {
        f.scanner->stopLooking();
        f.look(2, inventory, {id});
    }
    hold.go.release();
    QTRY_COMPARE(f.questions().size(), 2);
    QTRY_VERIFY(f.found().visit == (mounts ? 1 : 2) && f.found().mounts == mounts);
    QTest::qWait(40);
    QVERIFY(!f.measured(id));
}

// Another list of disks within the same visit. What was found for the old one
// must not get out, whatever it was doing: here it's still finding out which
// mount is on which disk.
void DiskDataTest::looksOldList()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.stack(u"dm-0"_s, {u"sda"_s, u"sdb"_s});
    f.root();
    f.mount(u"dm-0"_s, "/raid", "ext4");
    f.start();
    const auto old = f.typed();
    auto now = old;
    const auto id = old.disks[0].id;
    now.disks.removeLast(); // Gone, and the stack still names it.
    {
        Hold hold("mountinfo");
        f.look(1, old, {id});
        QVERIFY(hold.wait());
        f.look(1, now, {id}, {}, false, 0, 1);
        hold.go.release();
        QTRY_COMPARE(f.found().list, 1ULL);
    }
    QTest::qWait(40);
    QVERIFY(f.lists.count(0) == 0);
    QCOMPARE(f.questions(), QByteArrayList());
    QVERIFY(f.found().details.at(id).volumes->front().moreDisks && !f.measured(id));
    // The same while the disk is asked how full it is.
    LookFixture g;
    g.sata(u"sda"_s, u"0000:01:00.0"_s);
    g.root();
    g.mount(u"sda"_s, "/a", "ext4");
    QSemaphore started, go;
    g.wait = [&] { started.release(); go.tryAcquire(1, 5000); };
    g.start();
    auto inventory = g.typed();
    g.look(1, inventory, {inventory.disks[0].id});
    QVERIFY(QTest::qWaitFor([&] { return started.tryAcquire(); }, 3000));
    inventory.disks[0].available = false;
    g.look(1, inventory, {inventory.disks[0].id}, {}, false, 0, 1);
    go.release();
    QTRY_COMPARE(g.found().list, 1ULL);
    QTest::qWait(40);
    QVERIFY(!g.everMeasured);
}

// A size goes with the disks under it, before anybody has looked again.
void DiskDataTest::spaceLosesDisk()
{
    MountFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    auto inventory = f.list();
    const auto a = inventory.disks[0].id, b = inventory.disks[1].id;
    for (const bool gone : {true, false}) {
        DiskStore store;
        store.setInventory(inventory);
        DiskDetails details;
        details.temperature = DiskTemperature{40, {}, {}, 0};
        details.volumes = {DiskVolume{u"/raid"_s, u"/raid"_s, u"ext4"_s, {a, b}, false, DiskSpace{100, 73, 27}, 0},
                           DiskVolume{u"/own"_s, u"/own"_s, u"ext4"_s, {a}, false, DiskSpace{100, 20, 80}, 0}};
        store.setDetails(a, details);
        store.setInventory(inventory);
        QVERIFY(store.details(a) == details); // Nothing has changed.
        auto next = inventory;
        if (gone)
            next.disks.removeLast();
        else
            next.disks[1].available = false;
        store.setInventory(next);
        const auto &left = store.details(a);
        QCOMPARE(left.volumes->size(), 2);
        QVERIFY(!left.volumes->at(0).space && left.volumes->at(1).space);
        QVERIFY(left.temperature);
        QCOMPARE(left.fullest()->name, u"/own"_s);
    }
}

// The same number, place and disk don't make it the same mount.
void DiskDataTest::looksRemounted()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/a", "ext4");
    f.start();
    auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_VERIFY(f.measured(id));
    {
        const std::scoped_lock lock(f.mutex);
        f.space.reset(); // Nothing new from here on.
    }
    quint64 change = 0;
    const auto again = [&] {
        f.look(1, inventory, {id}, {}, false, ++change);
        return QTest::qWaitFor([&] { return f.found().mounts == change; }, 3000);
    };
    QVERIFY(again() && f.measured(id)); // Something else was mounted. The bar stays.
    f.identity = 2;
    QVERIFY(again() && !f.measured(id));
    // Where the kernel can't tell, a change is enough. No change isn't.
    f.identity = 0;
    const auto fill = [&] {
        {
            const std::scoped_lock lock(f.mutex);
            f.space = DiskSpace{1000, 100, 800};
        }
        const bool filled = again() && QTest::qWaitFor([&] { return f.measured(id); }, 3000);
        const std::scoped_lock lock(f.mutex);
        f.space.reset();
        return filled;
    };
    QVERIFY(fill());
    const auto asked = f.questions().size();
    f.look(1, inventory, {id}, {}, false, change);
    QTRY_COMPARE(f.questions().size(), asked + 1);
    QTest::qWait(40);
    QVERIFY(f.measured(id));
    QVERIFY(again() && !f.measured(id));
    // Not confirmed as the same disk any more: neither asked nor shown.
    QVERIFY(fill());
    inventory.disks.front().available = false;
    f.look(1, inventory, {id}, {}, false, change);
    QTRY_VERIFY(!f.measured(id));
}

// Nobody watches the mounts while the page is closed.
void DiskDataTest::looksUnwatched_data()
{
    QTest::addColumn<QByteArray>("type");
    QTest::addColumn<int>("identity");
    QTest::addColumn<bool>("kept");
    QTest::newRow("the same") << QByteArray("ext4") << 1 << true;
    QTest::newRow("another") << QByteArray("ext4") << 2 << false;
    QTest::newRow("can't tell") << QByteArray("ext4") << 0 << false;
    QTest::newRow("vfat, the same") << QByteArray("vfat") << 1 << true;
    QTest::newRow("vfat, another") << QByteArray("vfat") << 2 << false;
}

void DiskDataTest::looksUnwatched()
{
    QFETCH(QByteArray, type);
    QFETCH(int, identity);
    QFETCH(bool, kept);
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.root();
    f.mount(u"sda"_s, "/a", type);
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id}, {{id, f.now()}});
    QTRY_VERIFY(f.measured(id));
    f.scanner->stopLooking();
    f.identity = identity;
    {
        const std::scoped_lock lock(f.mutex);
        f.space.reset();
        f.last = {};
        f.everMeasured = false;
    }
    const bool asks = type == "ext4" || kept;
    f.look(2, inventory, {id});
    QTRY_COMPARE(f.found().visit, 2ULL);
    QTRY_COMPARE(f.questions().size(), asks ? 2 : 1);
    QTest::qWait(40);
    QCOMPARE(f.questions().size(), asks ? 2 : 1);
    QCOMPARE(f.measured(id), kept);
    const std::scoped_lock lock(f.mutex);
    QCOMPARE(f.everMeasured, kept); // Not even for a moment.
}

// Whatever it's reading when the page is left or closed, nothing is asked
// afterwards. Goes through every read there is, one at a time.
void DiskDataTest::stopsEverywhere_data()
{
    QTest::addColumn<bool>("close");
    QTest::newRow("leave") << false;
    QTest::newRow("close") << true;
}

void DiskDataTest::stopsEverywhere()
{
    QFETCH(bool, close);
    int held = 0, during = 0;
    for (int nth = 1; nth < 200; ++nth) {
        LookFixture f;
        const auto sensor = u"sys/devices/pci0000:00/0000:01:00.0/nvme/nvme0/hwmon3/"_s;
        f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
        f.number(f.canonical(u"sys/block/nvme0n1"_s));
        f.write(sensor + u"name"_s, "nvme\n");
        for (const auto &file : {u"temp1_input"_s, u"temp1_max"_s, u"temp1_crit"_s})
            f.write(sensor + file, "50000\n");
        f.write(u"sys/devices/pci0000:00/0000:01:00.0/power/runtime_status"_s, "active\n");
        if (!f.realRoot(u"nvme0n1"_s, "ext4"))
            QSKIP("No / in the mount list.");
        f.start();
        const auto inventory = f.typed();
        spaceCalls = 0;
        std::atomic<int> count = 0, commands = 0;
        QSemaphore reached, go;
        setReadHook([&](const QByteArray &path) {
            commands += path.contains("/temp1_");
            if (++count == nth) {
                reached.release();
                go.tryAcquire(1, 5000);
            }
        });
        f.look(1, inventory, {inventory.disks.front().id}, {}, true);
        const bool stopped = QTest::qWaitFor([&] { return reached.tryAcquire(); }, 250);
        if (!stopped) {
            setReadHook({});
            QCOMPARE(spaceCalls.load(), 1);
            QCOMPARE(commands.load(), 3);
            break;
        }
        ++held;
        const int before = spaceCalls * 10 + commands;
        during += before > 0;
        close ? f.scanner.reset() : f.scanner->stopLooking();
        go.release();
        QTest::qWait(12);
        setReadHook({});
        QCOMPARE(spaceCalls * 10 + commands, before);
    }
    // At least eight checks of the power state and nine of the disk.
    QVERIFY2(held > 20 && during > 5 && during < held, qPrintable(u"%1 of %2"_s.arg(during).arg(held)));
}

// The disk changes, falls asleep or was last active too long ago while the
// way to its mount is being checked.
void DiskDataTest::changesOnTheWay_data()
{
    QTest::addColumn<int>("change");
    QTest::newRow("nothing") << 0;
    QTest::newRow("another disk") << 1;
    QTest::newRow("asleep") << 2;
    QTest::newRow("long ago") << 3;
    // Reading the power state can take its time as well (#528).
    QTest::newRow("nothing, late") << 4;
    QTest::newRow("long ago, late") << 5;
}

void DiskDataTest::changesOnTheWay()
{
    QFETCH(int, change);
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.number(f.canonical(u"sys/block/sda"_s));
    if (!f.realRoot(u"sda"_s, "vfat"))
        QSKIP("No / in the mount list.");
    const bool late = change >= 4;
    if (late)
        f.write(u"sys/devices/pci0000:00/0000:01:00.0/power/runtime_status"_s, "active\n");
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    spaceCalls = 0;
    Hold hold(late ? "/power" : "/fdinfo");
    f.look(1, inventory, {id}, {{id, f.now()}});
    QVERIFY(hold.wait());
    if (change == 1)
        f.set(u"sda"_s, u"diskseq"_s, "99\n");
    else if (change == 2)
        f.write(u"sys/devices/pci0000:00/0000:01:00.0/power/runtime_status"_s, "suspended\n");
    else if (change == 3 || change == 5)
        later = 11;
    hold.go.release();
    if (change == 0 || change == 4) {
        QTRY_VERIFY(f.measured(id));
        QCOMPARE(spaceCalls.load(), 1);
        return;
    }
    QTest::qWait(60);
    QCOMPARE(spaceCalls.load(), 0);
    QVERIFY(!f.measured(id));
}

void DiskDataTest::looksCovered()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/mnt/a", "ext4");
    f.start();
    auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_VERIFY(f.measured(id));
    // Covered: its number isn't what's seen there any more.
    f.mount(u"0:9"_s, "/mnt", "nfs4", "s:/x");
    f.look(1, inventory, {id}, {}, false, 1);
    QTRY_VERIFY(f.found().mounts == 1 && !f.measured(id));
    QCOMPARE(f.questions().size(), 1);
    // A disk that can't be confirmed, or another one in its place.
    LookFixture g;
    g.sata(u"sda"_s, u"0000:01:00.0"_s);
    g.root();
    g.mount(u"sda"_s, "/a", "ext4");
    g.start();
    inventory = g.typed();
    inventory.disks.front().available = false;
    g.look(1, inventory, {inventory.disks.front().id});
    QTRY_COMPARE(g.found().visit, 1ULL);
    inventory.disks.front().available = true;
    g.set(u"sda"_s, u"diskseq"_s, "99\n");
    g.look(2, inventory, {inventory.disks.front().id});
    QTRY_COMPARE(g.found().visit, 2ULL);
    QTest::qWait(40);
    QCOMPARE(g.questions(), QByteArrayList());
}

namespace
{
// A sensor file that blocks until it's fed.
struct Pipe {
    explicit Pipe(const QString &file) : path(QFile::encodeName(file))
    {
        QFile::remove(file);
        QDir().mkpath(QFileInfo(file).path());
        QCOMPARE(::mkfifo(path.constData(), 0600), 0);
    }
    // Waits until somebody reads it, and then keeps them waiting.
    bool hold()
    {
        return QTest::qWaitFor([this] {
            fd = ::open(path.constData(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
            return fd >= 0;
        }, 5000);
    }
    void answer(const QByteArray &text)
    {
        QCOMPARE(::write(fd, text.constData(), size_t(text.size())), ssize_t(text.size()));
        ::close(std::exchange(fd, -1));
    }
    // Nobody comes, for as long as it takes to be sure.
    bool untouched() const
    {
        return !QTest::qWaitFor([this] {
            const int probe = ::open(path.constData(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
            if (probe >= 0)
                ::close(probe);
            return probe >= 0;
        }, 150);
    }
    QByteArray path;
    int fd = -1;
};

struct HeatFixture : LookFixture {
    QString sensor = u"sys/devices/pci0000:00/0000:01:00.0/nvme/nvme0/hwmon3/"_s;
    HeatFixture()
    {
        nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
        root();
        write(sensor + u"name"_s, "nvme\n");
        write(sensor + u"temp1_input"_s, "39000\n");
        write(sensor + u"temp1_max"_s, "90000\n");
        write(sensor + u"temp1_crit"_s, "94000\n");
        start();
    }
    std::optional<DiskTemperature> heat(const DiskId &id)
    {
        const auto findings = found();
        const auto details = findings.details.find(id);
        return details == findings.details.end() ? std::nullopt : details->second.temperature;
    }
};
}

void DiskDataTest::heat()
{
    HeatFixture f;
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id}, {}, true);
    QTRY_VERIFY(f.heat(id) && f.heat(id)->critical);
    QCOMPARE(f.heat(id)->celsius, 39);
    QCOMPARE(f.heat(id)->warning, 90);
    // A burst of mounts brings looks, not commands to the drive.
    f.write(f.sensor + u"temp1_input"_s, "63000\n");
    for (quint64 change = 1; change <= 3; ++change)
        f.look(1, inventory, {id}, {}, true, change);
    QTRY_COMPARE(f.found().mounts, 3ULL);
    QTest::qWait(40);
    QCOMPARE(f.heat(id)->celsius, 39);
    f.look(2, inventory, {id}, {}, true, 3);
    QTRY_VERIFY(f.heat(id) && f.heat(id)->celsius == 63);
    // Not on All disks.
    f.look(3, inventory, {id}, {}, false, 3);
    QTRY_VERIFY(f.found().visit == 3 && !f.heat(id));
    // Another drive under the same name.
    f.set(u"nvme0n1"_s, u"diskseq"_s, "77\n");
    f.look(4, inventory, {id}, {}, true, 3);
    QTRY_COMPARE(f.found().visit, 4ULL);
    QTest::qWait(40);
    QVERIFY(!f.heat(id));
}

void DiskDataTest::heatLimitFails()
{
    HeatFixture f;
    const auto max = f.path(f.sensor + u"temp1_max"_s);
    QVERIFY(QFile::remove(max) && QDir().mkpath(max));
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id}, {}, true);
    QTRY_VERIFY(f.heat(id) && f.heat(id)->critical);
    QVERIFY(!f.heat(id)->warning);
    QVERIFY(QDir(max).removeRecursively());
    f.write(f.sensor + u"temp1_max"_s, "90000\n");
    later = 11;
    f.look(1, inventory, {id}, {}, true, 1);
    QTRY_VERIFY(f.heat(id) && f.heat(id)->warning == 90);
}

// Ten seconds from one request to the next, whatever else happens.
void DiskDataTest::heatDue()
{
    HeatFixture f;
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id}, {}, true);
    QTRY_VERIFY(f.heat(id) && f.heat(id)->critical);
    const auto first = f.heat(id)->timeMs;
    f.write(f.sensor + u"temp1_input"_s, "63000\n");
    later = 9;
    f.look(1, inventory, {id}, {}, true, 1); // Something was mounted.
    QTRY_COMPARE(f.found().mounts, 1ULL);
    QTest::qWait(100);
    QCOMPARE(f.heat(id)->celsius, 39);
    // And then without anybody asking.
    QTRY_COMPARE_WITH_TIMEOUT(f.heat(id)->celsius, 63, 3000);
    const auto pause = f.heat(id)->timeMs - first;
    QVERIFY2(pause >= 10000 && pause < 10300, qPrintable(QString::number(pause)));
    // Nobody is there when it's due the next time.
    later = 18;
    f.look(1, inventory, {id}, {}, true, 2);
    QTRY_COMPARE(f.found().mounts, 2ULL);
    f.scanner->stopLooking();
    const int results = f.results;
    Pipe input(f.path(f.sensor + u"temp1_input"_s));
    clockCalls = 0;
    QTest::qWait(1100);
    QVERIFY(input.untouched());
    QCOMPARE(f.results, results);
    QVERIFY2(clockCalls < 50, qPrintable(QString::number(clockCalls))); // The thread sleeps.
}

// A limit that came at the wrong moment is read again, not shown later.
void DiskDataTest::heatRejected_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<bool>("power");
    QTest::newRow("warning, disk") << u"temp1_max"_s << false;
    QTest::newRow("warning, power") << u"temp1_max"_s << true;
    QTest::newRow("critical, disk") << u"temp1_crit"_s << false;
    QTest::newRow("critical, power") << u"temp1_crit"_s << true;
}

void DiskDataTest::heatRejected()
{
    QFETCH(QString, file);
    QFETCH(bool, power);
    HeatFixture f;
    const auto status = u"sys/devices/pci0000:00/0000:01:00.0/power/runtime_status"_s;
    f.write(status, "active\n");
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    const auto sequence = QByteArray::number(id.sequence) + '\n';
    const auto limit = [&] {
        const auto heat = f.heat(id);
        return !heat ? std::nullopt : file == u"temp1_max" ? heat->warning : heat->critical;
    };
    Pipe slow(f.path(f.sensor + file));
    f.look(1, inventory, {id}, {}, true);
    QVERIFY(slow.hold());
    QTRY_VERIFY(f.heat(id));
    power ? f.write(status, "suspended\n") : f.set(u"nvme0n1"_s, u"diskseq"_s, "?\n");
    slow.answer("88000\n");
    QTest::qWait(60);
    QVERIFY(!limit());
    // Everything is back, and the drive says something else now.
    power ? f.write(status, "active\n") : f.set(u"nvme0n1"_s, u"diskseq"_s, sequence);
    QVERIFY(QFile::remove(f.path(f.sensor + file)));
    f.write(f.sensor + file, "85000\n");
    f.write(f.sensor + u"temp1_input"_s, "63000\n");
    later = 11;
    f.look(1, inventory, {id}, {}, true);
    QTRY_VERIFY(f.heat(id) && f.heat(id)->celsius == 63 && limit());
    QCOMPARE(limit(), 85);
}

void DiskDataTest::heatOld()
{
    HeatFixture f;
    auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    Pipe warning(f.path(f.sensor + u"temp1_max"_s));
    f.look(1, inventory, {id}, {}, true);
    QVERIFY(warning.hold());
    QTRY_VERIFY(f.heat(id));
    f.write(f.sensor + u"temp1_input"_s, "?\n");
    later = 31; // The limit took that long.
    warning.answer("90000\n");
    QTRY_VERIFY(!f.heat(id));
    // A newer look at the same visit says the drive can't be confirmed.
    HeatFixture g;
    inventory = g.typed();
    Pipe input(g.path(g.sensor + u"temp1_input"_s)), limit(g.path(g.sensor + u"temp1_max"_s));
    g.look(1, inventory, {inventory.disks.front().id}, {}, true);
    QVERIFY(input.hold());
    inventory.disks.front().available = false;
    g.look(1, inventory, {inventory.disks.front().id}, {}, true);
    input.answer("41000\n");
    QVERIFY(limit.untouched());
    QVERIFY(!g.heat(inventory.disks.front().id));
    // Something is mounted meanwhile. It's still the same drive's temperature.
    HeatFixture h;
    inventory = h.typed();
    Pipe slow(h.path(h.sensor + u"temp1_input"_s));
    h.look(1, inventory, {inventory.disks.front().id}, {}, true);
    QVERIFY(slow.hold());
    h.look(1, inventory, {inventory.disks.front().id}, {}, true, 1);
    slow.answer("42000\n");
    QTRY_VERIFY(h.found().mounts == 1 && h.heat(inventory.disks.front().id));
    QCOMPARE(h.heat(inventory.disks.front().id)->celsius, 42);
    // Called off before the request: that doesn't count as one.
    HeatFixture k;
    inventory = k.typed();
    {
        Hold hold("diskseq", 2); // The first is for finding the sensor.
        k.look(1, inventory, {inventory.disks.front().id}, {}, true);
        QVERIFY(hold.wait());
        inventory.disks.front().available = false;
        k.look(1, inventory, {inventory.disks.front().id}, {}, true, 1);
    }
    QTRY_COMPARE(k.found().mounts, 1ULL);
    QTest::qWait(30);
    QVERIFY(!k.heat(inventory.disks.front().id));
    inventory.disks.front().available = true;
    k.look(1, inventory, {inventory.disks.front().id}, {}, true, 1);
    QTRY_VERIFY_WITH_TIMEOUT(k.heat(inventory.disks.front().id), 2000);
}

// The type comes a little after the disk, in the same visit.
void DiskDataTest::heatLateType()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    const auto sensor = u"sys/devices/pci0000:00/0000:01:00.0/hwmon/hwmon4/"_s;
    f.write(sensor + u"name"_s, "drivetemp\n");
    f.write(sensor + u"temp1_input"_s, "31000\n");
    f.start();
    const auto early = f.list();
    const auto id = early.disks.front().id;
    f.look(1, early, {id}, {}, true);
    QTRY_COMPARE(f.found().visit, 1ULL);
    f.look(1, f.typed(), {id}, {}, true);
    QTRY_VERIFY(f.found().details.at(id).temperature);
    QCOMPARE(f.found().details.at(id).temperature->celsius, 31);
    // It has no limits, which is an answer too: the thread rests.
    QTest::qWait(30);
    clockCalls = 0;
    QTest::qWait(60);
    QVERIFY2(clockCalls < 20, qPrintable(QString::number(clockCalls)));
}

void DiskDataTest::heatHangs()
{
    HeatFixture f;
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    // A limit that hangs doesn't hold back the temperature.
    Pipe warning(f.path(f.sensor + u"temp1_max"_s)), critical(f.path(f.sensor + u"temp1_crit"_s));
    f.look(1, inventory, {id}, {}, true);
    QVERIFY(warning.hold());
    QTRY_VERIFY(f.heat(id));
    QCOMPARE(f.heat(id)->celsius, 39);
    // Left meanwhile: the other limit isn't asked.
    f.scanner->stopLooking();
    warning.answer("90000\n");
    QVERIFY(critical.untouched());
    // The same for the temperature itself.
    Pipe input(f.path(f.sensor + u"temp1_input"_s));
    f.look(2, inventory, {id}, {}, true);
    QVERIFY(input.hold());
    f.look(3, inventory, {id});
    input.answer("41000\n");
    QTRY_COMPARE(f.found().visit, 3ULL);
    QVERIFY(!f.heat(id) && warning.untouched());
    // And for closing, which doesn't wait.
    f.look(4, inventory, {id}, {}, true);
    QVERIFY(input.hold());
    QElapsedTimer timer;
    timer.start();
    f.scanner.reset();
    QVERIFY(timer.elapsed() < 1000);
    input.answer("42000\n");
    QVERIFY(warning.untouched());
}

// Swapped while the sensor was being read: it could be either one's.
void DiskDataTest::heatSwapped()
{
    HeatFixture f;
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    Pipe input(f.path(f.sensor + u"temp1_input"_s)), warning(f.path(f.sensor + u"temp1_max"_s));
    f.look(1, inventory, {id}, {}, true);
    QVERIFY(input.hold());
    f.set(u"nvme0n1"_s, u"diskseq"_s, "88\n");
    input.answer("88000\n");
    QVERIFY(warning.untouched());
    QVERIFY(!f.heat(id));
    // Between the two limits, too.
    HeatFixture g;
    const auto again = g.typed();
    Pipe first(g.path(g.sensor + u"temp1_max"_s)), second(g.path(g.sensor + u"temp1_crit"_s));
    g.look(1, again, {again.disks.front().id}, {}, true);
    QVERIFY(first.hold());
    g.set(u"nvme0n1"_s, u"diskseq"_s, "88\n");
    first.answer("90000\n");
    QVERIFY(second.untouched());
    QVERIFY(g.heat(again.disks.front().id) && !g.heat(again.disks.front().id)->warning);
}

// The numbers belong to a filesystem on a disk, not to a place in the list.
void DiskDataTest::looksOtherDisk()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/a", "ext4");
    f.start();
    auto inventory = f.typed();
    f.look(1, inventory, {inventory.disks.front().id});
    QTRY_VERIFY(f.measured(inventory.disks.front().id));
    f.set(u"sda"_s, u"diskseq"_s, "123\n");
    {
        const std::scoped_lock lock(f.mutex);
        f.space.reset(); // The new one doesn't answer.
    }
    inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(2, inventory, {id});
    QTRY_COMPARE(f.questions().size(), 2);
    QTRY_VERIFY(f.found().details.contains(id));
    QVERIFY(!f.measured(id));
}

// A FAT stick that has done nothing for a while. It can't spin up, but it can
// be suspended.
void DiskDataTest::looksStick()
{
    LookFixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:01:00.0"_s, u"usb@1-1"_s});
    f.number(f.canonical(u"sys/block/sda"_s));
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.set(u"sda"_s, u"removable"_s, "1\n");
    f.root();
    f.mount(u"sda"_s, "/run/media/someone/STICK", "vfat");
    f.start();
    const auto status = u"sys/devices/pci0000:00/0000:01:00.0/1-1/power/runtime_status"_s;
    f.write(status, "suspended\n");
    const auto inventory = f.typed();
    QCOMPARE(inventory.disks.front().power.size(), 1);
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_COMPARE(f.found().visit, 1ULL);
    QTest::qWait(50);
    QCOMPARE(f.questions(), QByteArrayList());
    f.write(status, "active\n");
    f.look(2, inventory, {id});
    QTRY_VERIFY(f.measured(id));
}

void DiskDataTest::looksWhenAwake()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.set(u"sda"_s, u"queue/rotational"_s, "1\n");
    f.root();
    f.mount(u"sda"_s, "/x", "vfat");
    f.start();
    const auto inventory = f.typed();
    const auto id = inventory.disks.front().id;
    f.look(1, inventory, {id});
    QTRY_COMPARE(f.found().visit, 1ULL);
    QTest::qWait(50);
    QCOMPARE(f.questions(), QByteArrayList()); // It might be asleep.
    f.look(1, inventory, {id}, {{id, f.now() - 10500}}); // Too long ago, judged when it's asked.
    QTest::qWait(60);
    QCOMPARE(f.questions(), QByteArrayList());
    f.look(1, inventory, {id}, {{id, f.now()}}); // It just did something.
    QTRY_VERIFY(f.measured(id));
    f.look(1, inventory, {id}); // Counted once, in memory from now on.
    QTRY_COMPARE(f.questions().size(), 2);
    // Mounted again, it would count again.
    f.identity = 2;
    f.look(1, inventory, {id}, {}, false, 1);
    QTRY_COMPARE(f.found().mounts, 1ULL);
    QTest::qWait(50);
    QCOMPARE(f.questions().size(), 2);
    f.look(1, inventory, {id}, {{id, f.now()}}, false, 1);
    QTRY_COMPARE(f.questions().size(), 3);
    // Even when the change is noticed only on the way there.
    QTRY_VERIFY(f.measured(id));
    f.identity = 3;
    f.look(1, inventory, {id}, {}, false, 1);
    QTest::qWait(60);
    QCOMPARE(f.questions().size(), 3);
    QVERIFY(!f.measured(id)); // And the number isn't this mount's.
    // Suspended: not even that.
    f.write(u"sys/devices/pci0000:00/0000:01:00.0/power/runtime_status"_s, "suspended\n");
    f.look(1, inventory, {id}, {{id, f.now()}});
    QTest::qWait(80);
    QCOMPARE(f.questions().size(), 3);
}

void DiskDataTest::looksStop()
{
    LookFixture f;
    f.sata(u"sda"_s, u"0000:01:00.0"_s);
    f.sata(u"sdb"_s, u"0000:02:00.0"_s);
    f.root();
    f.mount(u"sda"_s, "/a", "ext4");
    f.mount(u"sdb"_s, "/b", "ext4");
    std::mutex gate;
    std::atomic<int> waiting = 0;
    f.wait = [&] { ++waiting; const std::scoped_lock lock(gate); };
    f.start();
    const auto inventory = f.typed();
    const auto a = inventory.disks[0].id, b = inventory.disks[1].id;
    std::unique_lock hold(gate);
    f.look(1, inventory, {a, b});
    QTRY_COMPARE(waiting.load(), 1);
    f.scanner->stopLooking();
    const int results = f.results;
    hold.unlock();
    QTest::qWait(80);
    QCOMPARE(f.questions(), QByteArrayList{"/a"}); // The next disk is left alone.
    QCOMPARE(f.results, results);
    // A → All → A: the answer for the first visit doesn't count for the third.
    hold.lock();
    f.look(2, inventory, {a});
    QTRY_COMPARE(waiting.load(), 2);
    f.look(3, inventory, {b});
    hold.unlock();
    QTRY_VERIFY(f.found().visit == 3 && f.measured(b));
    QCOMPARE(f.questions().last(), "/b");
}

void DiskDataTest::lookStuck()
{
    auto f = std::make_unique<LookFixture>();
    f->sata(u"sda"_s, u"0000:01:00.0"_s);
    f->root();
    f->mount(u"sda"_s, "/a", "ext4");
    const auto gate = std::make_shared<std::pair<std::mutex, std::atomic<int>>>();
    DiskSources sources;
    sources.space = [gate](const QByteArray &) -> std::optional<DiskSpace> {
        ++gate->second;
        const std::scoped_lock lock(gate->first);
        return DiskSpace{};
    };
    std::unique_lock hold(gate->first);
    std::atomic<int> results = 0;
    auto scanner = std::make_unique<DiskScanner>([](const DiskInventory &) {}, f->paths, sources);
    scanner->setFound([&](const DiskFindings &) { ++results; });
    const auto inventory = f->list();
    scanner->look({1, 0, 0, inventory, {inventory.disks.front().id}, {}, false});
    QTRY_COMPARE(gate->second.load(), 1);
    QCOMPARE(results.load(), 1); // The name is there while the size hangs.
    for (int i = 0; i < 50; ++i)
        scanner->look({1, 0, 0, inventory, {inventory.disks.front().id}, {}, false});
    QElapsedTimer timer;
    timer.start();
    scanner.reset();
    QVERIFY(timer.elapsed() < 1000);
    hold.unlock();
    QTest::qWait(60);
    QCOMPARE(gate->second.load(), 1);
    QCOMPARE(results.load(), 1);
}

void DiskDataTest::exactPercent()
{
    DiskVolume volume;
    for (int n = 0; n <= 100; ++n) {
        volume.space = DiskSpace{409600, quint64(n) * 4096, quint64(100 - n) * 4096};
        QCOMPARE(volume.percent(), n);
    }
}

void DiskDataTest::detailsExpire()
{
    DiskStore store;
    Disk disk;
    disk.id = {1, 1};
    store.setInventory({{disk}, 0});
    DiskDetails details;
    DiskVolume volume;
    volume.name = u"/"_s;
    volume.space = DiskSpace{1000, 100, 900};
    volume.spaceTimeMs = 10000;
    details.volumes = {volume};
    details.temperature = DiskTemperature{40, {}, {}, 20000};
    QVERIFY(store.setDetails(disk.id, details) && !store.setDetails(disk.id, details));
    QVERIFY(!store.expireDetails(40000));
    QVERIFY(store.expireDetails(40001));
    QVERIFY(!store.details(disk.id).volumes->front().space); // The row stays.
    QCOMPARE(store.details(disk.id).volumes->front().name, u"/"_s);
    QVERIFY(store.details(disk.id).temperature);
    QVERIFY(store.expireDetails(50001) && !store.details(disk.id).temperature);
    // When it last finished something. A disk that's only busy may be asleep
    // and just starting up.
    const auto sample = [&](std::chrono::nanoseconds at, quint64 n, quint32 busy) {
        store.applySample({{disk.id, counters(at, n, 0, 0, 0, 0, 0, busy)}}, 2000ms, false, false, 0);
    };
    sample(10s, 0, 0);
    QVERIFY(store.finished().empty());
    sample(12s, 5, 9);
    sample(14s, 5, 20);
    sample(16s, 5, 30);
    QCOMPARE(store.finished(), (std::map<DiskId, qint64>{{disk.id, 10000}})); // From 10 s on, not later.
    QVERIFY(!store.series(disk.id)->history.last().idle);
}

void DiskDataTest::scannerPublishes()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    std::mutex mutex;
    QList<DiskInventory> lists;
    const auto count = [&] { const std::scoped_lock lock(mutex); return lists.size(); };
    DiskScanner scanner([&](const DiskInventory &inventory) { const std::scoped_lock lock(mutex); lists << inventory; }, f.paths);
    scanner.scan();
    QTRY_COMPARE(count(), 2); // The list first, then what comes from queue/.
    QVERIFY(!lists[0].disks.front().counting);
    QCOMPARE(lists[1].disks.front().counting, true);
    scanner.scan();
    QTest::qWait(50);
    QCOMPARE(count(), 2); // Nothing changed, nobody is woken.
    f.set(u"nvme0n1"_s, u"queue/iostats"_s, "0\n");
    scanner.scan();
    QTRY_COMPARE(count(), 3);
    QCOMPARE(lists[2].disks.front().counting, false);
    QVERIFY(QDir().rename(f.path(u"sys/block"_s), f.path(u"sys/gone"_s)));
    scanner.scan();
    QTest::qWait(50);
    QCOMPARE(count(), 3); // A failed scan keeps the list.
    QVERIFY(QDir().mkpath(f.path(u"sys/block"_s)));
    scanner.scan();
    QTRY_COMPARE(count(), 4);
    QVERIFY(lists[3].disks.isEmpty());
}

void DiskDataTest::scannerStuck()
{
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:01:00.0"_s}); // Needs two reads that can wait.
    struct Gate {
        std::mutex mutex;
        std::condition_variable wake;
        bool open = false;
        std::atomic<int> waiting = 0, passed = 0;
    };
    const auto gate = std::make_shared<Gate>();
    DiskSources sources;
    sources.queue = [gate](const QByteArray &, const char *) -> std::optional<QByteArray> {
        ++gate->waiting;
        std::unique_lock lock(gate->mutex);
        gate->wake.wait(lock, [&] { return gate->open; });
        ++gate->passed;
        return "1";
    };
    const auto published = std::make_shared<std::atomic<int>>(0);
    auto token = std::make_shared<int>();
    const std::weak_ptr<int> alive = token;
    auto scanner = std::make_unique<DiskScanner>([published, token](const DiskInventory &) { ++*published; }, f.paths, sources);
    token.reset();
    scanner->scan();
    QTRY_COMPARE(gate->waiting.load(), 1);
    QCOMPARE(published->load(), 1); // The disk is listed although it hangs.
    for (int i = 0; i < 100; ++i)
        scanner->scan();
    QCOMPARE(gate->waiting.load(), 1);
    QElapsedTimer timer;
    timer.start();
    scanner.reset();
    QVERIFY(timer.elapsed() < 1000);
    {
        const std::scoped_lock lock(gate->mutex);
        gate->open = true;
        gate->wake.notify_all();
    }
    QTRY_VERIFY(alive.expired()); // The thread is done with everything it owned.
    QCOMPARE(gate->passed.load(), 1); // And it didn't ask the disk again.
    QCOMPARE(published->load(), 1);
}

// What is known about one disk must not wait for the next one.
void DiskDataTest::scannerStuckNeighbour()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    f.nvme(u"nvme1n1"_s, u"0000:02:00.0"_s, u"nvme1"_s);
    struct Gate {
        std::mutex mutex;
        std::condition_variable wake;
        bool open = true;
        QByteArray first = "1";
        std::atomic<int> waiting = 0;
    };
    const auto gate = std::make_shared<Gate>();
    DiskSources sources;
    sources.queue = [gate](const QByteArray &name, const char *) -> std::optional<QByteArray> {
        std::unique_lock lock(gate->mutex);
        if (name == "nvme0n1")
            return gate->first;
        ++gate->waiting;
        gate->wake.wait(lock, [&] { return gate->open; });
        --gate->waiting;
        return "1";
    };
    const auto set = [&](bool open, const QByteArray &first) {
        const std::scoped_lock lock(gate->mutex);
        gate->open = open;
        gate->first = first;
        gate->wake.notify_all();
    };
    std::mutex mutex;
    DiskInventory last;
    const auto counting = [&](int i) {
        const std::scoped_lock lock(mutex);
        return last.disks.size() > i ? last.disks[i].counting : std::nullopt;
    };
    DiskScanner scanner([&](const DiskInventory &inventory) { const std::scoped_lock lock(mutex); last = inventory; },
                        f.paths, sources);
    set(false, "0"); // First scan.
    scanner.scan();
    QTRY_COMPARE(gate->waiting.load(), 1);
    QCOMPARE(counting(0), false);
    QCOMPARE(counting(1), std::nullopt);
    set(true, "1");
    QTRY_COMPARE(counting(1), true);
    scanner.scan();
    QTRY_COMPARE(counting(0), true);
    set(false, "0"); // Turned off later.
    scanner.scan();
    QTRY_COMPARE(counting(0), false);
    QTRY_COMPARE(gate->waiting.load(), 1);
    set(true, "1");
}

void DiskDataTest::scannerRetries()
{
    if (::geteuid() == 0)
        QSKIP("Root can read everything.");
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    const auto folder = QFileInfo(f.path(u"sys/block/nvme0n1"_s)).canonicalFilePath();
    const auto permissions = QFile::permissions(folder);
    QVERIFY(QFile::setPermissions(folder, {}));
    std::atomic<int> disks = -1;
    DiskScanner scanner([&](const DiskInventory &inventory) { disks = int(inventory.disks.size()); }, f.paths);
    scanner.scan();
    QTRY_COMPARE(disks.load(), 0);
    QVERIFY(QFile::setPermissions(folder, permissions));
    QTRY_COMPARE_WITH_TIMEOUT(disks.load(), 1, 5000); // Without another request.
}

// The answer about counting must not wait for the same disk's next one.
void DiskDataTest::scannerStuckType()
{
    Fixture f;
    f.disk(u"sda"_s, {u"pci0000:00"_s, u"pci@0000:01:00.0"_s});
    struct Gate {
        std::mutex mutex;
        std::condition_variable wake;
        bool open = false;
        std::atomic<int> waiting = 0;
    };
    const auto gate = std::make_shared<Gate>();
    DiskSources sources;
    sources.queue = [gate](const QByteArray &, const char *name) -> std::optional<QByteArray> {
        if (QByteArrayView(name) == "iostats")
            return "0";
        std::unique_lock lock(gate->mutex);
        ++gate->waiting;
        gate->wake.wait(lock, [&] { return gate->open; });
        return "0";
    };
    std::mutex mutex;
    QList<Disk> disks;
    const auto last = [&] { const std::scoped_lock lock(mutex); return disks.isEmpty() ? Disk() : disks.last(); };
    DiskScanner scanner([&](const DiskInventory &inventory) {
        const std::scoped_lock lock(mutex);
        disks << inventory.disks.front();
    }, f.paths, sources);
    scanner.scan();
    QTRY_COMPARE(gate->waiting.load(), 1);
    QCOMPARE(last().counting, false);
    QCOMPARE(last().type, DiskType::Unknown);
    {
        const std::scoped_lock lock(gate->mutex);
        gate->open = true;
        gate->wake.notify_all();
    }
    QTRY_COMPARE(last().type, DiskType::Ssd);
    scanner.scan();
    QTest::qWait(50);
    QCOMPARE(gate->waiting.load(), 1); // Never asked again.
}

void DiskDataTest::scannerClosedWhileListing()
{
    Fixture f;
    f.nvme(u"nvme0n1"_s, u"0000:01:00.0"_s, u"nvme0"_s);
    struct Gate {
        std::mutex mutex;
        std::condition_variable wake;
        bool open = false;
        std::atomic<int> models = 0, queue = 0;
    };
    const auto gate = std::make_shared<Gate>();
    DiskSources sources;
    const auto sequence = f.path(u"sys/block/nvme0n1/diskseq"_s);
    sources.model = [gate, sequence](const QString &) {
        std::unique_lock lock(gate->mutex);
        const int call = ++gate->models;
        gate->wake.wait(lock, [&] { return gate->open; });
        QFile file(sequence); // Different every time, so the disk is never settled.
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write(QByteArray::number(100 + call) + '\n');
        return QString();
    };
    sources.queue = [gate](const QByteArray &, const char *) { ++gate->queue; return std::optional<QByteArray>("1"); };
    auto token = std::make_shared<std::atomic<int>>(0);
    const std::weak_ptr<std::atomic<int>> alive = token;
    const auto published = std::make_shared<std::atomic<int>>(0);
    auto scanner = std::make_unique<DiskScanner>([published, token](const DiskInventory &) { ++*published; }, f.paths, sources);
    token.reset();
    scanner->scan();
    QTRY_COMPARE(gate->models.load(), 1);
    scanner.reset();
    {
        const std::scoped_lock lock(gate->mutex);
        gate->open = true;
        gate->wake.notify_all();
    }
    QTRY_VERIFY(alive.expired());
    QCOMPARE(gate->models.load(), 1);
    QCOMPARE(gate->queue.load(), 0);
    QCOMPARE(published->load(), 0);
}

QTEST_GUILESS_MAIN(DiskDataTest)
#include "diskdata-test.moc"
