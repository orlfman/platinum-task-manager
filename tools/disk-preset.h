// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/aboutwindow.h"
#include "disk/diskpage.h"

#include <QTimer>
#include <cmath>

namespace About::Mockup
{
constexpr qint64 DiskEndMs = 240000;

// Made-up disks that show each state of the page.
struct DiskPreview
{
    // Opens the window's own page, without looking for real disks unless live.
    static DiskStore &open(AboutWindow &window, bool live = false)
    {
        if (!live) {
            window.m_makeDiskScanner = [](DiskScanner::Publish) { return std::unique_ptr<DiskScanner>{}; };
            window.m_makeDiskWatcher = [] { return std::unique_ptr<DiskWatcher>{}; };
        }
        window.selectPage(AboutWindow::Page::Disk);
        return window.m_diskStore;
    }

    // Once the window has started up, stops everything that would put the
    // present into the made-up past. False: not yet, ask again.
    static bool freeze(AboutWindow &window)
    {
        if (!window.devicesReady() || window.m_refreshActive)
            return false;
        window.m_clockSettings->loaded = {};
        window.setPageInterval(AboutWindow::Page::Disk, UpdateInterval::Paused);
        window.applySettings({false, UpdateInterval::TwoSeconds, {false, false, false, false, false, false}});
        return !window.recording();
    }

    // Everything populate() made up is still there and recent enough to show.
    static bool intact(const DiskStore &store, int points = 240)
    {
        const auto &list = store.inventory().disks;
        for (int i = 0; i < list.size(); ++i) {
            const auto *series = store.series(list[i].id);
            const auto &found = store.details(list[i].id);
            const auto expected = details(i);
            if (!series->rates || series->history.size() < points || series->history.last().timeMs != store.end()
                || found.temperature.has_value() != expected.temperature.has_value()
                || !found.volumes || found.volumes->size() != expected.volumes->size())
                return false;
            for (int n = 0; n < expected.volumes->size(); ++n)
                if (found.volumes->at(n).space.has_value() != expected.volumes->at(n).space.has_value())
                    return false;
        }
        return true;
    }

    // The same details, as if they had just been read.
    static void renewDetails(DiskPage &page, const DiskStore &store, qint64 now)
    {
        std::map<DiskId, DiskDetails> found;
        const auto &list = store.inventory().disks;
        for (int i = 0; i < list.size(); ++i) {
            auto &entry = found[list[i].id] = details(i);
            if (entry.temperature)
                entry.temperature->timeMs = now;
            for (auto &volume : *entry.volumes)
                volume.spaceTimeMs = now;
        }
        page.setDetails(found);
    }

    static DiskVolume volume(const QString &path, const char *type, double total, double used, double reserved = 0)
    {
        constexpr double GiB = 1024. * 1024 * 1024;
        DiskVolume result;
        result.name = result.path = path;
        result.type = QString::fromLatin1(type);
        if (total > 0)
            result.space = DiskSpace{quint64(total * GiB), quint64(used * GiB), quint64((total - used - reserved) * GiB)};
        result.spaceTimeMs = DiskEndMs;
        return result;
    }

    static DiskInventory inventory(int count = 6)
    {
        using namespace Qt::StringLiterals;
        DiskInventory result;
        const auto add = [&](const char *name, const QString &model, DiskType type, quint64 bytes) {
            Disk disk;
            disk.id = {quint64(result.disks.size() + 1), quint64(result.disks.size() + 1)};
            disk.kernelName = name;
            disk.model = model;
            disk.type = type;
            disk.bytes = bytes;
            disk.removable = disk.exchangeableMedia = type == DiskType::Usb;
            disk.counting = true;
            disk.system = result.disks.isEmpty();
            if (result.disks.size() < count)
                result.disks.append(disk);
        };
        add("nvme2n1", u"Samsung SSD 990 PRO 4TB"_s, DiskType::Nvme, 4000787030016);
        add("nvme0n1", u"WD_BLACK SN850X 4000GB"_s, DiskType::Nvme, 4000787030016);
        add("nvme1n1", u"WD_BLACK SN850X 4000GB"_s, DiskType::Nvme, 4000787030016);
        add("sda", u"Samsung SSD 860 EVO 2TB"_s, DiskType::Ssd, 2000398934016);
        add("sdb", u"ST4000DM004-2CV104"_s, DiskType::HardDisk, 4000787030016);
        add("sdc", u"PNY USB 3.2.1 FD"_s, DiskType::Usb, 31042043904);
        return result;
    }

    static DiskDetails details(int index)
    {
        using namespace Qt::StringLiterals;
        DiskDetails result;
        const auto temperature = [&](int now, int warning, int critical) { result.temperature = {now, warning, critical, DiskEndMs}; };
        switch (index) {
        case 0:
            result.volumes = {volume(u"/"_s, "ext4", 3650, 184, 186), volume(u"/boot"_s, "vfat", 2, .33)};
            temperature(39, 82, 85);
            break;
        case 1:
            result.volumes = {volume(u"/home"_s, "ext4", 3666, 614, 186)};
            temperature(41, 90, 94);
            break;
        case 2:
            result.volumes = {volume(u"/mnt/games"_s, "ext4", 3666, 2710, 0)};
            temperature(78, 90, 94);
            break;
        case 3:
            result.volumes = {volume(u"/mnt/media"_s, "xfs", 900, 789), volume(u"/opt"_s, "ext4", 100, 12),
                              volume(u"/srv/backup"_s, "ext4", 600, 578), volume(u"/var/lib/containers"_s, "btrfs", 200, 91)};
            break;
        case 4:
            result.volumes = QList<DiskVolume>();
            break;
        case 5:
            result.volumes = {volume(u"/run/media/user/STICK"_s, "vfat", 0, 0)};
            result.volumes->front().name = u"STICK"_s;
            break;
        }
        if (!result.volumes->isEmpty())
            result.mainMount = result.volumes->front().name;
        return result;
    }

    // All readings take the live path from counters to graph.
    static void populate(DiskPage &page, DiskStore &store, int disks = 6, int points = 240)
    {
        page.setInventory(inventory(disks));
        const auto &list = store.inventory().disks;
        std::map<DiskId, DiskDetails> found;
        for (int i = 0; i < list.size(); ++i)
            found[list[i].id] = details(i);
        page.setDetails(found);
        struct Load { double read, write, busy, ms; }; // MB/s at the peak, busy share, ms per request.
        constexpr std::array<Load, 6> loads{{{4, 22, .06, .9}, {260, 40, .22, .4}, {1900, 6, .85, .3}, {0, 0, 0, 0}, {120, 12, .95, 9}, {58, .1, .98, 1.6}}};
        std::vector<DiskReading> readings(size_t(list.size()));
        for (int i = 0; i < list.size(); ++i) {
            DiskCounters counters;
            counters.id = list[i].id;
            counters.reads = 90000;
            counters.writes = 120000;
            counters.readSectors = quint64(4.6 * 2097152 * (i + 1));
            counters.writtenSectors = quint64(3.3 * 2097152);
            readings[size_t(i)] = {list[i].id, counters};
        }
        for (int step = -1; step < points; ++step) {
            const qint64 now = DiskEndMs - (points - 1 - step) * 500;
            for (int i = 0; i < list.size(); ++i) {
                const auto &load = loads[size_t(i)];
                auto &counters = *readings[size_t(i)].counters;
                counters.sampledAt = std::chrono::milliseconds(now);
                const double wave = std::max(0., std::sin(step * .06 + i) + .4 * std::sin(step * .31 + 2 * i) + .15);
                const double other = std::abs(std::sin(step * .043 + i * 1.7));
                const double read = std::min(1., wave / 1.4), write = .15 + .85 * other * other;
                const auto sectors = [](double megabytes) { return quint64(megabytes * 2048 / 2); };
                counters.readSectors += sectors(load.read * read);
                counters.writtenSectors += sectors(load.write * write);
                const auto requests = quint64(load.read * read * 4 + load.write * write * 4);
                counters.reads += requests / 2;
                counters.writes += requests - requests / 2;
                counters.readMs += quint32(requests * load.ms);
                counters.busyMs += quint32(500 * std::min(1., load.busy * std::max(read, .3 * write)));
            }
            page.applySample(readings, std::chrono::milliseconds(500), step < 0, false, now);
        }
    }
};
}
