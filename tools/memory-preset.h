// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "memory/memdata.h"
#include "memory/mempage.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cmath>

namespace About::Mockup
{
constexpr qint64 MemoryEndMs = 120000;
constexpr quint64 MemoryTotalKib = 65065664;

inline MemoryPageSnapshot memorySnapshot(bool minimal = false)
{
    constexpr auto GiB = 1048576ULL;
    MemoryPageSnapshot snapshot;
    auto &mem = snapshot.meminfo;
    mem.summary = {MemoryTotalKib, 6 * GiB, MemoryTotalKib - 8 * GiB};
    snapshot.inUse = 8 * GiB;
    snapshot.available = mem.summary.available;
    snapshot.free = *mem.summary.free;
    snapshot.modified = 15242;
    snapshot.standby = *snapshot.available - snapshot.free - snapshot.modified;
    mem.committed = 25480396;
    mem.commitLimit = 109182114;
    snapshot.overcommit = 0;
    snapshot.cached = 47710824;
    snapshot.kernelReclaimable = 1468006;
    mem.sUnreclaim = 410000;
    snapshot.kernelUnreclaimable = 520192;
    mem.vmallocUsed = 64288;
    mem.swapTotal = 0;
    snapshot.swapUsedKib = 0;
    if (minimal)
        return snapshot;

    snapshot.installedKib = 64 * GiB;
    snapshot.reservedKib = *snapshot.installedKib - MemoryTotalKib;
    snapshot.moduleType = QStringLiteral("DDR5");
    snapshot.speedMts = 6000;
    snapshot.slotsUsed = 2;
    snapshot.slotsTotal = 4;
    snapshot.formFactors = {QStringLiteral("DIMM")};
    MemoryModule module;
    module.present = true;
    module.sizeBytes = 32 * GiB * 1024;
    module.speedMts = 6400;
    module.configuredSpeedMts = 6000;
    module.rank = 2;
    module.configuredVoltage = 1.35;
    module.locator = QStringLiteral("DIMM A2");
    module.type = snapshot.moduleType;
    module.formFactor = snapshot.formFactors.first();
    module.manufacturer = QStringLiteral("Example Memory");
    module.partNumber = QStringLiteral("EX32-6400");
    snapshot.modules.append(module);
    module.slot = 2;
    module.locator = QStringLiteral("DIMM B2");
    snapshot.modules.append(module);
    snapshot.pressure.some = MemoryPressure::Average{0.04, 0.02, 0.01};
    snapshot.pressure.full = MemoryPressure::Average{0.01, 0, 0};
    mem.swapTotal = 81786210;
    snapshot.swapUsedKib = 3896;
    snapshot.swaps = SwapDevices{{QStringLiteral("/dev/zram0"), QStringLiteral("partition"), 65009000, 3896},
                                      {QStringLiteral("/dev/swap"), QStringLiteral("partition"), 16777210, 0}};
    snapshot.compressed = {3989504, 824320, 1802240};
    snapshot.zram.append({QStringLiteral("zram0"), true, snapshot.compressed});
    snapshot.dimms = {{QStringLiteral("hwmon9"), QStringLiteral("24-0050"), 144, 0, 0},
                      {QStringLiteral("hwmon10"), QStringLiteral("24-0052"), 137, 0, 0}};
    snapshot.hottestDimmDegrees = 36;
    return snapshot;
}

inline MemoryHistory memoryHistory(int cadence)
{
    MemoryHistory history;
    const int spacing = cadence == 500 ? 499 : cadence; // Dense ring with sub-ms cadence jitter.
    for (qint64 time = 0; time <= MemoryEndMs; time += spacing) {
        const auto phase = time / 1000.;
        const double fraction = 0.13 + 0.023 * std::sin(phase / 8) + (phase > 36 ? 0.09 : 0)
            - (phase > 81 ? 0.06 : 0) + 0.008 * std::cos(phase);
        history.append({time, quint64(MemoryTotalKib * fraction), false, cadence});
    }
    return history;
}

inline std::optional<SystemPaths> memoryFixturePaths(const QTemporaryDir &fixture)
{
    if (!fixture.isValid())
        return std::nullopt;
    const auto write = [&fixture](const QString &name, QByteArrayView text) {
        QFile file(fixture.filePath(name));
        return QDir().mkpath(QFileInfo(file).absolutePath()) && file.open(QIODevice::WriteOnly)
            && file.write(text.data(), text.size()) == text.size();
    };
    if (!write(QStringLiteral("etc/os-release"), "PRETTY_NAME=CachyOS\n")
        || !write(QStringLiteral("proc/sys/kernel/osrelease"), "7.3.7-cachyos\n")
        || !write(QStringLiteral("sys/devices/system/cpu/online"), "0-23\n"))
        return std::nullopt;
    SystemPaths paths;
    paths.root = fixture.path();
    return paths;
}

inline MemoryPage *openMemory(QWidget &window)
{
    for (auto *action : window.actions()) {
        if (action->shortcut() == QKeySequence("Ctrl+4")) {
            action->trigger();
            break;
        }
    }
    return window.findChild<MemoryPage *>();
}
}
