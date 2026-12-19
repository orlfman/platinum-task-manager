// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpudata.h"
#include "ui/historyring.h"

#include <QList>
#include <QString>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <tuple>

class AboutWindowTest;

namespace About
{
QString clockReasonText(ClockStatus status);

enum class CpuType { Plain, Performance, Efficiency };
struct CpuColumn {
    int cpu = 0;
    CpuType type = CpuType::Plain;
    bool favored = false;
    std::optional<int> package, core, sibling, siblingLeader;
    std::optional<double> usage, clockMHz, maxMHz, temperature;
    std::optional<bool> online;
    bool noClock = false; // A regular sample read no clock for this online CPU (#75).
    CpuCoreTemperatureReason temperatureReason{};
    CpuTemperatureState temperatureState = CpuTemperatureState::Normal;
    CpuClockNote clockNote = CpuClockNote::Sysfs;
    auto topologyKey() const { return std::tie(cpu, type, favored, package, core, sibling, siblingLeader, maxMHz); }
    bool operator==(const CpuColumn &) const = default;
};
struct CpuPoint {
    qint64 timeMs = 0;
    std::optional<double> p, e; // Percent of total machine capacity. Missing P marks a break.
    bool breakBefore = false; // First point after a pause or missed interval.
    int cadenceMs = 2000;
};

using CpuHistory = HistoryRing<CpuPoint>;

struct PackageTemperature {
    int package;
    double celsius;
    CpuTemperatureKind kind{};
    CpuTemperatureLimits limits{};
    CpuTemperatureState state = CpuTemperatureState::Normal;
    bool operator==(const PackageTemperature &) const = default;
};
struct CpuPageHardware {
    QString processor;
    bool reading = false;
    std::optional<int> cores, threads, pCores, eCores;
    QList<int> favored;
    struct ClockLimits {
        std::optional<double> maxMHz, baseMHz;
        bool operator==(const ClockLimits &) const = default;
    };
    ClockLimits plainClocks, favoredPClocks, otherPClocks, eClocks;
    bool operator==(const CpuPageHardware &) const = default;
};
struct CpuPageReadings {
    std::optional<double> usage, watts;
    CpuSpeed speed, pSpeed, eSpeed; // pCapacity controls whether the pair is shown.
    bool onlineUnknown = false;
    QList<PackageTemperature> packages;
    std::optional<double> hottestCore;
    std::optional<CpuTemperatureFallback> coreTemperatureFallback;
    QList<int> offline;
    CpuPowerPresence powerPresence = CpuPowerPresence::Unknown;
    CpuPowerReason powerReason{};
    CpuTemperatureReason temperatureReason{};
    std::optional<bool> hasTemperatureSensors, hasCoreTemperatureSensors;
    std::optional<std::array<double, 3>> load;
    std::optional<double> pCapacity; // Online P-thread fraction. Absent on plain CPUs.
    std::optional<qint64> endTimeMs;
};
struct CpuPageView : CpuPageHardware, CpuPageReadings {
    QList<CpuPoint> history;
    QList<CpuColumn> cpus;
};

CpuPageView cpuPageView(const MachineInfo *machine, const CpuSnapshot *sample,
                        std::optional<double> usage, std::optional<double> capacity, bool regular,
                        bool includeCores = false, bool includeCoreTemperatures = true);
QList<CpuColumn> cpuColumns(const MachineInfo *machine, std::span<const CpuReading> readings, bool regular,
                            std::span<const CpuReading> temperatures);

class CpuPage final : public QWidget
{
    Q_OBJECT
public:
    explicit CpuPage(QWidget *parent = nullptr, const CpuHistory *history = nullptr);
    ~CpuPage() override;
    void setView(const CpuPageView &view);
    void setMachine(const MachineInfo *machine);
    void setSampleView(const CpuSnapshot *sample, std::optional<double> usage, std::optional<double> capacity,
                       qint64 end, bool regular, bool retainSpeed);
    void setTemperatureSensorPresence(const CpuSnapshot &sample);
    void setCoreReadings(const MachineInfo *machine, std::span<const CpuReading> readings, bool regular,
                         std::span<const CpuReading> temperatures);
    void setHistoryFrozen(bool frozen);
    void showHistoryThrough(qint64 end);
    bool showingLiveCores() const;
    static int requiredWidth(const QFont &normal, const QFont &small, int cpus);

Q_SIGNALS:
    void coreViewChanged(bool showing);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    friend class ::AboutWindowTest;
    const CpuHistory *m_liveHistory;
    std::unique_ptr<CpuHistory> m_frozenHistory;

    struct Contents;
    std::unique_ptr<Contents> d;
    void applyReadings(CpuPageReadings readings, bool refreshPlot);
    void retranslate();
    void applyStaticTexts();
    void apply();
    void refreshVisibleGraph();
};
}
