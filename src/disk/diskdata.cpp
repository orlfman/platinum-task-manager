// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskdata.h"
#include "diskmounts.h"
#include "data/samplefile_p.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <tuple>
#include <vector>

#ifdef PTM_HAVE_LIBUDEV
#include <libudev.h>
#endif

namespace About
{
namespace
{
using namespace Qt::StringLiterals;
using namespace std::chrono;
using Detail::Fd;
using Detail::number;

struct Field {
    std::optional<QByteArray> text;
    int error = 0;
    bool missing() const { return error == ENOENT; } // The kernel doesn't have it.
};

Field readField(int directory, const char *name)
{
    Fd fd(::openat(directory, name, O_RDONLY | O_CLOEXEC));
    if (fd.value < 0)
        return {{}, errno};
    char text[512];
    ssize_t size;
    do {
        size = ::pread(fd.value, text, sizeof(text), 0);
    } while (size < 0 && errno == EINTR);
    if (size < 0)
        return {{}, errno};
    return {QByteArray(text, size).trimmed()};
}

std::optional<QByteArray> field(int directory, const char *name)
{
    return readField(directory, name).text;
}

Fd openDisk(const SystemPaths &paths, const QByteArray &name)
{
    const auto path = QFile::encodeName(paths.path(u"sys/block/"_s)) + name;
    return Fd(::open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
}

// An opened sysfs folder outlives its disk, but has no files left then.
bool removed(int directory)
{
    return ::faccessat(directory, "stat", F_OK, 0) != 0 && (errno == ENOENT || errno == ENODEV);
}

std::optional<DiskId> diskId(int directory)
{
    struct stat info{};
    if (::fstat(directory, &info) != 0)
        return {};
    DiskId id{info.st_ino, 0};
    const auto text = readField(directory, "diskseq");
    if (text.missing()) // Before Linux 5.15. Any other failure proves nothing.
        return id;
    const auto sequence = text.text ? number<quint64>(*text.text) : std::nullopt;
    if (!sequence)
        return {};
    id.sequence = *sequence;
    return id;
}

bool numbered(QByteArrayView name, QByteArrayView prefix)
{
    return name.size() > prefix.size() && name.startsWith(prefix)
        && std::all_of(name.begin() + prefix.size(), name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

enum class Local { No, Yes, Unknown };

struct Connection {
    Local local = Local::No;
    bool usb = false, multipath = false;
};

Local absentOrUnknown(int error)
{
    return error == ENOENT ? Local::No : Local::Unknown;
}

Local nvmeTransport(int controller)
{
    // pci.c and apple.c, against tcp, rdma, fc and loop.
    const auto transport = readField(controller, "transport");
    if (!transport.text)
        return absentOrUnknown(transport.error);
    return transport.text == "pcie" || transport.text == "apple-nvme" ? Local::Yes : Local::No;
}

Fd openFolder(const QByteArray &path)
{
    return Fd(::open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
}

Connection nvmeConnection(const QByteArray &device)
{
    Connection result;
    auto parent = openFolder(device);
    if (parent.value < 0) {
        result.local = absentOrUnknown(errno);
        return result;
    }
    if (::faccessat(parent.value, "transport", F_OK, 0) == 0 || errno != ENOENT) {
        result.local = nvmeTransport(parent.value);
        return result;
    }
    // nvme_mpath_set_live() makes the subsystem the parent, and
    // nvme_init_subsystem() links every controller there.
    const std::unique_ptr<DIR, int (*)(DIR *)> folder(::fdopendir(parent.value), ::closedir);
    if (!folder) {
        result.local = Local::Unknown;
        return result;
    }
    const int directory = std::exchange(parent.value, -1); // Closed by folder.
    for (;;) {
        errno = 0;
        const auto *entry = ::readdir(folder.get());
        if (!entry) {
            if (errno)
                result.local = Local::Unknown;
            return result;
        }
        if (!numbered(entry->d_name, "nvme"))
            continue;
        const Fd controller(::openat(directory, entry->d_name, O_RDONLY | O_DIRECTORY | O_CLOEXEC));
        result.local = controller.value < 0 ? absentOrUnknown(errno) : nvmeTransport(controller.value);
        if (result.local != Local::Yes)
            return result;
        result.multipath = true;
    }
}

// A device link alone doesn't make a disk local: rbd and NVMe over TCP have one.
Connection connection(const QByteArray &name, const QByteArray &device, const QByteArray &devices)
{
    if (name.startsWith("nvme"))
        return nvmeConnection(device);
    Connection result;
    static constexpr std::array buses{"pci", "usb", "mmc", "virtio", "xen", "vmbus", "platform"};
    for (auto path = device; path.size() > devices.size(); path.truncate(path.lastIndexOf('/'))) {
        const auto folder = QByteArrayView(path).sliced(path.lastIndexOf('/') + 1);
        // scsi_transport_iscsi.c names sessions, scsi_transport_fc.c remote
        // ports. SRP puts its port next to the target instead of above it
        // (srp_rport_add), so look for its host class.
        if (numbered(folder, "session") || folder.startsWith("rport-"))
            return {};
        if (numbered(folder, "host")) {
            const bool srp = ::access((path + "/srp_host").constData(), F_OK) == 0;
            if (srp || errno != ENOENT)
                return {srp ? Local::No : Local::Unknown};
        }
        char target[512];
        const auto size = ::readlink((path + "/subsystem").constData(), target, sizeof(target));
        if (size < 0) {
            if (errno != ENOENT)
                return {Local::Unknown};
            continue;
        }
        const QByteArrayView link(target, size);
        const auto bus = link.sliced(link.lastIndexOf('/') + 1);
        if (std::ranges::any_of(buses, [bus](const char *known) { return bus == known; }))
            result.local = Local::Yes;
        result.usb |= bus == "usb";
    }
    return result;
}

#ifdef PTM_HAVE_LIBUDEV
// udev replaces everything outside its safe set by \xNN.
QString decoded(const char *text)
{
    const QByteArrayView encoded(text ? text : "");
    QByteArray result;
    for (qsizetype i = 0; i < encoded.size(); ++i) {
        if (encoded.sliced(i).startsWith("\\x") && encoded.size() - i >= 4) {
            unsigned char value = 0;
            const auto digits = encoded.sliced(i + 2, 2);
            const auto [end, error] = std::from_chars(digits.begin(), digits.end(), value, 16);
            if (error == std::errc() && end == digits.end()) {
                result.append(char(value));
                i += 3;
                continue;
            }
        }
        result.append(encoded[i]);
    }
    return QString::fromUtf8(result);
}
#endif

QString joinedModel(QString vendor, QString model)
{
    vendor = vendor.simplified();
    model = model.simplified();
    // libata fills in ATA for every SATA disk.
    if (vendor.isEmpty() || vendor == u"ATA"_s || model.startsWith(vendor, Qt::CaseInsensitive))
        return model;
    return model.isEmpty() ? vendor : vendor + u' ' + model;
}

QString readModel(const QString &path, const QByteArray &name, int directory, bool live)
{
    const auto sysfs = [directory](const char *file) {
        return QString::fromUtf8(field(directory, file).value_or(QByteArray()));
    };
    if (name.startsWith("nvme"))
        return sysfs("device/model").simplified();
    if (name.startsWith("mmcblk"))
        return sysfs("device/name").simplified();
#ifdef PTM_HAVE_LIBUDEV
    // SCSI cuts the model to 16 characters. udev asked the disk itself.
    if (live) {
        const std::unique_ptr<udev, decltype(&udev_unref)> context(udev_new(), udev_unref);
        if (context) {
            const std::unique_ptr<udev_device, decltype(&udev_device_unref)> device(
                udev_device_new_from_syspath(context.get(), QFile::encodeName(path).constData()), udev_device_unref);
            if (device) {
                const auto model = joinedModel(decoded(udev_device_get_property_value(device.get(), "ID_VENDOR_ENC")),
                                               decoded(udev_device_get_property_value(device.get(), "ID_MODEL_ENC")));
                if (!model.isEmpty())
                    return model;
            }
        }
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(live);
#endif
    return joinedModel(sysfs("device/vendor"), sysfs("device/model"));
}

// Hard disks and SSDs stay unknown here, see readDiskType().
DiskType diskType(const QByteArray &name, int directory, bool usb)
{
    if (name.startsWith("nvme"))
        return DiskType::Nvme;
    if (name.startsWith("mmcblk")) {
        const auto kind = field(directory, "device/type").value_or(QByteArray());
        return kind == "SD" ? DiskType::SdCard : kind == "MMC" ? DiskType::Emmc : DiskType::Unknown;
    }
    if (name.startsWith("vd") || name.startsWith("xvd"))
        return DiskType::Virtual;
    return usb ? DiskType::Usb : DiskType::Unknown;
}

// Of a USB disk with a removable medium. Most are sticks and card readers that
// say nothing about it, and then rotational is 1. But there are hard disks in
// cartridges, and those give their speed (SBC-4, medium rotation rate). The
// kernel keeps that page in memory, since Linux 5.19 also for us.
std::optional<bool> removableMotor(int directory)
{
    const Fd fd(::openat(directory, "device/vpd_pgb1", O_RDONLY | O_CLOEXEC));
    if (fd.value < 0)
        return errno == ENOENT ? std::optional(false) : std::nullopt;
    unsigned char page[6];
    const auto size = ::pread(fd.value, page, sizeof(page), 0);
    if (size < 0)
        return {};
    const int rate = size == sizeof(page) ? page[4] << 8 | page[5] : 0; // 1: it doesn't turn.
    return rate > 0x400 && rate < 0xffff;
}

enum class Listed { Yes, No, Unknown };

Listed readDisk(Disk &disk, const QByteArray &name, const SystemPaths &paths, const DiskSources &sources)
{
    const auto directory = openDisk(paths, name);
    if (directory.value < 0)
        return errno == ENOENT || errno == ENODEV ? Listed::No : Listed::Unknown;
    // Virtual disks have no device: loop, zram, dm, md, nbd.
    if (::faccessat(directory.value, "device", F_OK, 0) != 0)
        return errno == ENOENT ? Listed::No : Listed::Unknown;
    const auto unknown = [&] { return removed(directory.value) ? Listed::No : Listed::Unknown; };
    const auto id = diskId(directory.value);
    if (!id)
        return unknown();
    // Multipath NVMe hides its separate paths. Kernels without that lack the file.
    const auto hidden = readField(directory.value, "hidden");
    if (!hidden.text && !hidden.missing())
        return unknown();
    if (hidden.text.value_or("0") != "0")
        return Listed::No;
    const auto size = field(directory.value, "size");
    const auto sectors = size ? number<quint64>(*size) : std::nullopt;
    if (!sectors || *sectors > std::numeric_limits<quint64>::max() / 512)
        return unknown();
    if (*sectors == 0)
        return Listed::No;
    const auto path = paths.path(u"sys/block/"_s) + QString::fromLatin1(name);
    const auto canonical = QFileInfo(path).canonicalFilePath();
    const auto device = QFileInfo(path + u"/device"_s).canonicalFilePath();
    const auto devices = QFileInfo(paths.path(u"sys/devices"_s)).canonicalFilePath();
    if (device.isEmpty() || devices.isEmpty() || !device.startsWith(devices + u'/'))
        return unknown();
    const auto link = connection(name, QFile::encodeName(device), QFile::encodeName(devices));
    if (link.local != Local::Yes)
        return link.local == Local::No ? Listed::No : unknown();

    disk = {};
    disk.id = *id;
    disk.kernelName = name;
    disk.slot = QFile::encodeName(canonical);
    disk.bytes = *sectors * 512;
    disk.multipath = link.multipath;
    disk.type = diskType(name, directory.value, link.usb);
    const auto removable = readField(directory.value, "removable");
    const auto events = readField(directory.value, "events");
    disk.removable = removable.text == "1" || link.usb || disk.type == DiskType::SdCard;
    if (disk.type == DiskType::Nvme || name.startsWith("mmcblk"))
        disk.motor = false;
    else if (link.usb && removable.text == "1")
        disk.motor = removableMotor(directory.value);
    // Only these can call inc_diskseq() on a disk that stays registered. If
    // it can't be told, watch the sequence rather than trust the disk.
    disk.exchangeableMedia = removable.text == "1" || !events.text.value_or(QByteArray()).isEmpty()
        || (!removable.text && !removable.missing()) || (!events.text && !events.missing());
    disk.model = sources.model ? sources.model(path).simplified()
                               : readModel(canonical, name, directory.value, paths.root == u"/"_s);
    // Everything above belongs to this disk only if it is still the same one.
    // Without diskseq the folder alone can't tell that its disk has gone.
    const bool same = diskId(directory.value) == id && (id->sequence || !removed(directory.value));
    return same ? Listed::Yes : unknown();
}

// Folder by folder: PCI addresses have a fixed width, and ata9 comes before ata10.
bool slotLess(QByteArrayView a, QByteArrayView b)
{
    const auto next = [](QByteArrayView &path) {
        const auto slash = path.indexOf('/');
        const auto folder = slash < 0 ? path : path.first(slash);
        path = slash < 0 ? QByteArrayView() : path.sliced(slash + 1);
        return std::make_tuple(folder.size(), folder);
    };
    while (!a.isEmpty() && !b.isEmpty()) {
        const auto x = next(a), y = next(b);
        if (x != y)
            return x < y;
    }
    return a.isEmpty() && !b.isEmpty();
}

bool diskLess(const Disk &a, const Disk &b)
{
    if (a.system.value_or(false) != b.system.value_or(false))
        return a.system.value_or(false);
    if (a.removable != b.removable)
        return b.removable;
    // Without diskseq the inode number grows with every new disk as well.
    if (a.removable && a.id != b.id)
        return std::tie(a.id.sequence, a.id.node) < std::tie(b.id.sequence, b.id.node);
    return slotLess(a.slot, b.slot);
}
}

std::optional<DiskInventory> listDisks(const SystemPaths &paths, const DiskSources &sources,
                                       const DiskInventory *previous, bool *complete)
{
    if (complete)
        *complete = true;
    const auto root = QFile::encodeName(paths.path(u"sys/block"_s));
    const std::unique_ptr<DIR, int (*)(DIR *)> folder(::opendir(root.constData()), ::closedir);
    if (!folder)
        return {};
    QList<Disk> disks;
    for (;;) {
        if (sources.stopped && sources.stopped())
            return {};
        errno = 0;
        const auto *entry = ::readdir(folder.get());
        if (!entry) {
            if (errno)
                return {};
            break;
        }
        const QByteArray name(entry->d_name);
        if (name.startsWith('.') || numbered(name, "sr") || numbered(name, "fd")
            || (name.startsWith("mmcblk") && (name.contains("boot") || name.contains("rpmb")))) {
            continue;
        }
        const auto known = [previous](auto member, const auto &value) -> const Disk * {
            if (!previous)
                return nullptr;
            const auto found = std::ranges::find(previous->disks, value, member);
            return found == previous->disks.end() ? nullptr : &*found;
        };
        Disk disk;
        auto listed = readDisk(disk, name, paths, sources);
        for (int attempt = 1; listed == Listed::Unknown && attempt < 3; ++attempt) {
            if (sources.stopped && sources.stopped())
                return {};
            listed = readDisk(disk, name, paths, sources);
        }
        if (listed == Listed::Yes) {
            if (const auto *old = known(&Disk::id, disk.id)) {
                disk.counting = old->counting;
                if (disk.type == DiskType::Unknown)
                    disk.type = old->type;
                if (!disk.motor)
                    disk.motor = old->motor;
                if (disk.slot == old->slot)
                    disk.power = old->power;
            }
            if (disk.power.isEmpty())
                disk.power = diskPowerFiles(disk, paths);
            disks.append(std::move(disk));
        } else if (listed == Listed::Unknown) {
            // Not knowing isn't a removal, and it isn't a new disk either.
            if (complete)
                *complete = false;
            if (const auto *old = known(&Disk::kernelName, name)) {
                disks.append(*old);
                disks.last().available = false;
            }
        }
    }
    DiskInventory result;
    result.disks = std::move(disks);
    if (const auto mounts = readDiskMounts(paths))
        markSystemDisks(result, *mounts, paths, sources);
    disks = std::move(result.disks);
    std::ranges::sort(disks, diskLess);
    result.omitted = int(std::max<qsizetype>(0, disks.size() - DiskInventory::MaxDisks));
    disks.resize(disks.size() - result.omitted);
    result.disks = std::move(disks);
    return result;
}

// Each read can wait for minutes, so the disk is checked before and after.
static std::optional<QByteArray> readQueue(const Disk &disk, const char *name, const SystemPaths &paths,
                                           const DiskSources &sources)
{
    const auto directory = openDisk(paths, disk.kernelName);
    if (diskId(directory.value) != disk.id || (sources.stopped && sources.stopped()))
        return {};
    const auto text = sources.queue ? sources.queue(disk.kernelName, name)
                                    : field(directory.value, (QByteArray("queue/") + name).constData()).value_or(QByteArray());
    return diskId(directory.value) == disk.id ? text.value_or(QByteArray()) : std::optional<QByteArray>();
}

bool readDiskCounting(Disk &disk, const SystemPaths &paths, const DiskSources &sources)
{
    const auto text = readQueue(disk, "iostats", paths, sources);
    if (!text)
        return false; // Not this disk any more, so nothing is known about it.
    // Unreadable means unknown, and an unknown reading must not look idle.
    disk.counting = text == "1";
    return text == "1" || text == "0";
}

bool readDiskType(Disk &disk, const SystemPaths &paths, const DiskSources &sources)
{
    // The cards and drives that aren't on the SCSI layer say what they are. A
    // virtual disk doesn't know what it's stored on.
    if (disk.motor || disk.type == DiskType::Virtual)
        return true;
    const auto text = readQueue(disk, "rotational", paths, sources);
    if (text != "0" && text != "1")
        return false;
    disk.motor = text == "1";
    if (disk.type == DiskType::Unknown)
        disk.type = *disk.motor ? DiskType::HardDisk : DiskType::Ssd;
    return true;
}

bool diskPresent(const Disk &disk, const SystemPaths &paths)
{
    const auto directory = openDisk(paths, disk.kernelName);
    return directory.value >= 0 && !removed(directory.value) && diskId(directory.value) == disk.id;
}

// The rules of the user's drivehealth 8858ebc, short_model().
QString shortDiskModel(const QString &model)
{
    static const QRegularExpression thousands(u"\\b(\\d+)000GB\\b"_s);
    auto result = model;
    result.remove(u" with Heatsink"_s);
    result.replace(u"Samsung SSD "_s, u"Samsung "_s);
    result.replace(u"WD_BLACK "_s, u"WD Black "_s);
    result.replace(thousands, u"\\1TB"_s);
    return result;
}

std::optional<DiskCounters> parseDiskStat(QByteArrayView text)
{
    // Linux has printed 11 fields since 2.5.69, 15 since 4.18 and 17 since
    // 5.5, and may add more. The last ones are discards and flushes.
    constexpr quint64 most32 = std::numeric_limits<quint32>::max();
    constexpr quint64 mostSectors = std::numeric_limits<quint64>::max() / 512;
    constexpr quint32 narrow = 1 << 3 | 1 << 7 | 1 << 8 | 1 << 9 | 1 << 10 | 1 << 14 | 1 << 16; // Printed with %u.
    std::array<quint64, 11> values;
    size_t count = 0;
    const char *position = text.begin();
    for (;; ++count) {
        while (position != text.end() && *position == ' ')
            ++position;
        // One line. Without its end the last field may be cut off.
        if (position == text.end())
            return {};
        if (*position == '\n')
            break;
        quint64 value;
        const auto [end, error] = std::from_chars(position, text.end(), value);
        if (error != std::errc() || end == text.end() || (*end != ' ' && *end != '\n')
            || (count < 17 && (narrow >> count & 1) && value > most32)) {
            return {};
        }
        if (count < values.size())
            values[count] = value;
        position = end;
    }
    if (count < values.size() || position + 1 != text.end() || values[2] > mostSectors || values[6] > mostSectors)
        return {};
    DiskCounters result;
    result.reads = values[0];
    result.readSectors = values[2];
    result.readMs = quint32(values[3]);
    result.writes = values[4];
    result.writtenSectors = values[6];
    result.writeMs = quint32(values[7]);
    result.busyMs = quint32(values[9]);
    return result;
}

std::optional<DiskRates> diskRates(const DiskCounters &previous, const DiskCounters &current)
{
    const auto elapsed = duration<double>(current.sampledAt - previous.sampledAt).count();
    if (previous.id != current.id || elapsed <= 0 || current.reads < previous.reads
        || current.writes < previous.writes || current.readSectors < previous.readSectors
        || current.writtenSectors < previous.writtenSectors) {
        return {};
    }
    DiskRates rates;
    rates.readBytesPerSecond = double(current.readBytes() - previous.readBytes()) / elapsed;
    rates.writtenBytesPerSecond = double(current.writtenBytes() - previous.writtenBytes()) / elapsed;
    // Subtract before widening, so each of them can wrap by itself.
    const quint32 busy = current.busyMs - previous.busyMs;
    const quint32 readMs = current.readMs - previous.readMs;
    const quint32 writeMs = current.writeMs - previous.writeMs;
    const double elapsedMs = elapsed * 1000;
    // Jiffies and uneven timing explain a small excess, nothing more.
    if (busy <= elapsedMs + std::max(elapsedMs / 10, 100.0))
        rates.activePercent = std::min(100.0, busy * 100 / elapsedMs);
    quint64 requests = 0;
    if (!__builtin_add_overflow(current.reads - previous.reads, current.writes - previous.writes, &requests) && requests)
        rates.response = DiskResponse{double(quint64(readMs) + writeMs) / double(requests), requests};
    return rates;
}

struct DiskCollector::State {
    struct Files {
        DiskId id;
        QByteArray kernelName;
        Fd stat, sequence;
        bool guarded = false; // Read the sequence after every stat.
        int failures = 0, wait = 0; // Calls to sit out before the next attempt.
    };
    SystemPaths paths;
    Clock clock;
    std::vector<Files> disks;

    bool open(Files &files) const
    {
        const auto directory = openDisk(paths, files.kernelName);
        if (directory.value < 0 || diskId(directory.value) != files.id)
            return false;
        files.stat.reset(::openat(directory.value, "stat", O_RDONLY | O_CLOEXEC));
        if (files.guarded)
            files.sequence.reset(::openat(directory.value, "diskseq", O_RDONLY | O_CLOEXEC));
        return files.stat.value >= 0 && (!files.guarded || files.sequence.value >= 0);
    }

    std::optional<DiskCounters> read(const Files &files) const
    {
        const auto text = [](int fd, std::span<char> buffer) {
            ssize_t size;
            do {
                size = ::pread(fd, buffer.data(), buffer.size(), 0);
            } while (size < 0 && errno == EINTR);
            return QByteArrayView(buffer.data(), std::max<ssize_t>(size, 0));
        };
        // 17 fields of at most 20 digits. An open file outlives its disk, but
        // only returns ENODEV then.
        char buffer[512];
        auto counters = parseDiskStat(text(files.stat.value, buffer));
        if (!counters)
            return {};
        if (clock) {
            counters->sampledAt = clock();
        } else {
            timespec time{};
            if (::clock_gettime(CLOCK_BOOTTIME, &time) != 0)
                return {};
            counters->sampledAt = seconds(time.tv_sec) + nanoseconds(time.tv_nsec);
        }
        // After the reading: a medium swapped before it is caught too.
        if (files.guarded && number<quint64>(text(files.sequence.value, buffer)) != files.id.sequence)
            return {};
        counters->id = files.id;
        return counters;
    }
};

DiskCollector::DiskCollector(const SystemPaths &paths, Clock clock)
    : m_state(std::make_unique<State>())
{
    m_state->paths = paths;
    m_state->clock = std::move(clock);
}

DiskCollector::~DiskCollector() = default;

void DiskCollector::setDisks(const DiskInventory &inventory)
{
    auto &state = *m_state;
    std::vector<State::Files> next;
    next.reserve(size_t(inventory.disks.size()));
    for (const auto &disk : inventory.disks) {
        // Without diskseq nothing tells one card from another.
        const bool guarded = disk.exchangeableMedia && disk.id.sequence;
        const auto old = std::ranges::find(state.disks, disk.id, &State::Files::id);
        auto &files = next.emplace_back();
        if (old != state.disks.end() && old->guarded == guarded) {
            files = std::move(*old);
            old->id = {};
        } else {
            files.id = disk.id;
            files.guarded = guarded; // Opened by the next reading.
        }
        files.kernelName = disk.kernelName;
    }
    state.disks = std::move(next);
}

bool DiskCollector::readCounters(std::vector<DiskReading> &output)
{
    auto &state = *m_state;
    output.resize(state.disks.size());
    bool outdated = false;
    for (size_t i = 0; i < state.disks.size(); ++i) {
        auto &files = state.disks[i];
        output[i] = {files.id, {}};
        if (files.wait > 0) {
            --files.wait;
            continue;
        }
        if (files.stat.value >= 0 || state.open(files))
            output[i].counters = state.read(files);
        if (output[i].counters) {
            files.failures = 0;
            continue;
        }
        files.stat.reset();
        files.sequence.reset();
        // Right away the first time, then after 1, 3, 7, 15 and 31 calls.
        files.wait = (1 << std::min(files.failures, 5)) - 1;
        ++files.failures;
        outdated = true;
    }
    return outdated;
}

#ifdef PTM_HAVE_LIBUDEV
struct DiskWatcher::State {
    std::unique_ptr<udev, decltype(&udev_unref)> context{nullptr, udev_unref};
    std::unique_ptr<udev_monitor, decltype(&udev_monitor_unref)> monitor{nullptr, udev_monitor_unref};
};

DiskWatcher::DiskWatcher() : m_state(std::make_unique<State>()) {}
DiskWatcher::~DiskWatcher() = default;

bool DiskWatcher::open()
{
    auto &state = *m_state;
    if (state.monitor)
        return true;
    state.context.reset(udev_new());
    if (!state.context)
        return false;
    // "udev" events arrive after the rules ran, so the model is there.
    state.monitor.reset(udev_monitor_new_from_netlink(state.context.get(), "udev"));
    if (!state.monitor
        || udev_monitor_filter_add_match_subsystem_devtype(state.monitor.get(), "block", "disk") < 0
        || udev_monitor_enable_receiving(state.monitor.get()) < 0) {
        close();
        return false;
    }
    return true;
}

void DiskWatcher::close()
{
    m_state->monitor.reset();
    m_state->context.reset();
}

int DiskWatcher::descriptor() const
{
    return m_state->monitor ? udev_monitor_get_fd(m_state->monitor.get()) : -1;
}

bool DiskWatcher::drain()
{
    if (!m_state->monitor)
        return false;
    bool changed = false;
    // Anything left keeps the descriptor readable for the next call.
    for (int event = 0; event < 64; ++event) {
        errno = 0;
        const std::unique_ptr<udev_device, decltype(&udev_device_unref)> device(
            udev_monitor_receive_device(m_state->monitor.get()), udev_device_unref);
        if (!device) {
            // ENOBUFS: the kernel dropped events we'll never see.
            changed |= errno != 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR;
            break;
        }
        const QByteArrayView path(udev_device_get_syspath(device.get()));
        changed |= !path.startsWith("/sys/devices/virtual/block/"); // loop, dm, md and zram.
    }
    return changed;
}
#else
struct DiskWatcher::State {};
DiskWatcher::DiskWatcher() = default;
DiskWatcher::~DiskWatcher() = default;
bool DiskWatcher::open() { return false; }
void DiskWatcher::close() {}
int DiskWatcher::descriptor() const { return -1; }
bool DiskWatcher::drain() { return false; }
#endif
}
