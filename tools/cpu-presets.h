// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Development executables only. Production receives CpuPageView from its caller.
#include "cpu/cpupage.h"
#include "cpu/cpudata.h"

#include <QAction>
#include <QStackedWidget>
#include <cmath>

namespace About::Mockup
{
inline const QStringList presets
    = { "this", "plain-8", "smt-hybrid", "amd-32", "amd-nodes", "temp-high", "temp-critical", "temp-derived", "temp-default", "temp-amd",
        "no-sensors", "many-128", "many-256", "missing", "long-name", "dense", "empty" };

inline CpuPageView preset(const QString &name)
{
    CpuPageView v;
    if (name == "empty")
        return v;
    const bool amd = name == "amd-32" || name == "amd-nodes" || name == "temp-amd";
    const bool smt = name == "smt-hybrid" || amd;
    const bool hybrid = name != "plain-8" && !amd && !name.startsWith("many-");
    const bool noSensors = name == "no-sensors";
    v.hasTemperatureSensors = !noSensors;
    v.hasCoreTemperatureSensors = !amd && !noSensors;
    const bool missing = name == "missing";
    using Source = CpuTemperatureLimitSource;
    const auto limits = name == "temp-derived" ? CpuTemperatureLimits{90, 105, Source::Derived}
        : amd || name == "temp-default"         ? CpuTemperatureLimits{}
                                               : CpuTemperatureLimits{85, 105, Source::Chip};
    const int threads = name == "plain-8" ? 8
        : smt                             ? 32
        : name == "many-128"              ? 128
        : name == "many-256"              ? 256
                                          : 24;
    const int pThreads = smt ? 16 : 8;
    v.processor = hybrid ? "Intel Core Ultra 7 270K Plus" : QString("Example %1-thread processor").arg(threads);
    if (amd)
        v.processor = "Example AMD Ryzen processor";
    if (name == "smt-hybrid")
        v.processor = "Example 8P + 16E SMT processor";
    if (name == "long-name")
        v.processor
            = QString("Very long processor model name with additional vendor and model details ").repeated(5);
    v.threads = threads - (missing ? 1 : 0);
    v.cores = hybrid ? 24 : smt ? 16 : threads;
    v.usage = 21.6;
    v.load = std::array { 1.21, 0.98, 0.87 };
    if (hybrid) {
        v.pCores = 8;
        v.eCores = 16;
        v.favored = { 1, 4 };
        v.pCapacity = double(pThreads) / *v.threads;
    }
    v.powerPresence = missing ? CpuPowerPresence::Absent : CpuPowerPresence::Present;
    if (missing) {
        v.speed.state = CpuSpeedState::NoClocks;
        v.pSpeed = v.eSpeed = v.speed;
        v.offline = { threads - 1 };
        v.powerReason = CpuPowerReason::Access;
    } else {
        v.speed.state = CpuSpeedState::Busy;
        v.speed.mhz = 4120;
        v.speed.busiest = CpuClockReading { 1, 4327 };
        v.speed.highest = CpuClockReading { 4, 5500 };
        v.speed.plainMeanMHz = 2811;
        if (amd) {
            const int celsius = name == "temp-amd" ? 82 : 41;
            v.packages = {{0, double(celsius), CpuTemperatureKind::Node, limits, limits.state(celsius)}};
            if (name == "amd-nodes" || name == "temp-amd") {
                const int second = name == "temp-amd" ? 96 : 54;
                v.packages.append({2, double(second), CpuTemperatureKind::Node, limits, limits.state(second)});
            }
        } else if (!noSensors) {
            const int celsius = name == "temp-critical" ? limits.criticalCelsius
                : name.startsWith("temp-")              ? limits.highCelsius
                                                        : 41;
            v.packages = {{0, double(celsius), CpuTemperatureKind::Package, limits, limits.state(celsius)}};
        }
        v.watts = 18.3;
        if (hybrid) {
            v.speed.busiest->kind = v.speed.highest->kind = CpuKind::Performance;
            v.pSpeed = v.speed;
            v.pSpeed.mhz = 4327;
            v.pSpeed.plainMeanMHz = 3500;
            v.eSpeed.state = CpuSpeedState::Busy;
            v.eSpeed.mhz = 3723;
            v.eSpeed.busiest = CpuClockReading{pThreads, 3500, CpuKind::Efficiency};
            v.eSpeed.highest = CpuClockReading{pThreads + 1, 3900, CpuKind::Efficiency};
            v.eSpeed.plainMeanMHz = 2466.5;
            v.favoredPClocks = {5500, 3700};
            v.otherPClocks = {5400, 3700};
            v.eClocks = {4700, 3200};
        } else {
            v.plainClocks = {5500, 3700};
        }
    }
    for (int i = 0; i < threads; ++i) {
        CpuColumn c;
        c.cpu = i;
        c.type = !hybrid ? CpuType::Plain : i < pThreads ? CpuType::Performance : CpuType::Efficiency;
        c.package = 0;
        c.core = smt && (i < 16 || !hybrid) ? (hybrid ? i % 8 : i % 16)
            : hybrid && i >= pThreads       ? 24 + i - pThreads
                                            : i;
        c.sibling = smt && (hybrid ? i >= 8 && i < 16 : i >= 16) ? 1 : 0;
        c.siblingLeader = *c.sibling ? i - (hybrid ? 8 : 16) : i;
        c.favored = hybrid && c.type == CpuType::Performance && (c.core == 1 || c.core == 4);
        c.online = !missing || i != threads - 1;
        if (c.online == true) {
            c.usage = i == 1 ? 41.3 : ((i * 73 + 81) % 430) / 10.;
            if (!missing) {
                c.clockMHz = i == 1 ? 4327 : i == 4 ? 5500 : 800 + (i * 173) % 3100;
                c.maxMHz = c.type == CpuType::Efficiency ? 4700 : c.favored ? 5500 : 5400;
                if (*v.hasCoreTemperatureSensors) {
                    int celsius = c.core == 1 ? 52 : 34 + *c.core % 13;
                    if (name.startsWith("temp-") && i == 1)
                        celsius = limits.highCelsius;
                    if (name == "temp-critical" && i == 4)
                        celsius = limits.criticalCelsius;
                    c.temperature = celsius;
                    c.temperatureState = limits.state(celsius);
                    c.temperatureReason = CpuCoreTemperatureReason::None;
                }
            } else {
                c.noClock = true;
                c.temperatureReason = CpuCoreTemperatureReason::NoCoreSensor;
            }
        }
        v.cpus.append(c);
    }
    v.endTimeMs = CpuHistory::SpanMs;
    const bool dense = name == "dense";
    const int cadence = dense ? 500 : 2000;
    // 1 ms of early capture per tick keeps all 241 points inside the half-open window.
    const int spacing = dense ? cadence - 1 : cadence;
    const int count = dense ? CpuHistory::Capacity : int(CpuHistory::SpanMs) / cadence;
    for (int i = 0; i < count; ++i) {
        const double p = 8 + std::abs(std::sin(i * .43)) * 11 + ((i % 17) == 0 ? 10 : 0);
        const double e = 1 + std::abs(std::cos(i * .32)) * 8;
        if (!dense && i >= 16 && i <= 18)
            continue;
        v.history.append({ (i + 1) * spacing, hybrid ? p : p + e, hybrid ? std::optional(e) : std::nullopt,
                           i == (dense ? 78 : 19), cadence });
    }
    v.history.last().p = hybrid ? 14.2 : 21.6;
    if (hybrid)
        v.history.last().e = 7.4;
    return v;
}
inline CpuPage *open(QWidget &window)
{
    for (auto *action : window.actions()) {
        if (action->shortcut() == QKeySequence("Ctrl+3"))
            action->trigger();
    }
    return window.findChild<CpuPage *>();
}
}
