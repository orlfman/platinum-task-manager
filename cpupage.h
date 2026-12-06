// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <tuple>

namespace About
{
struct CpuSnapshot;
struct CpuReading;
struct MachineInfo;
enum class CpuCoreTemperatureReason : quint8;
enum class CpuTemperatureReason;
enum class CpuPowerReason;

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
    auto topologyKey() const { return std::tie(cpu, type, favored, package, core, sibling, siblingLeader, maxMHz); }
    bool operator==(const CpuColumn &) const = default;
};
struct CpuPoint {
    qint64 timeMs = 0;
    std::optional<double> p, e; // Percent of total machine capacity. Missing P marks a break.
    bool breakBefore = false; // First point after a pause or missed interval.
    int cadenceMs = 2000;
};

class CpuHistory
{
public:
    static constexpr int Capacity = 241;
    static constexpr qint64 SpanMs = 120000;

    int size() const { return m_size; }
    bool isEmpty() const { return m_size == 0; }
    const CpuPoint &operator[](int index) const { return m_points[(m_first + index) % Capacity]; }
    const CpuPoint &last() const { return (*this)[m_size - 1]; }
    void append(CpuPoint point);

private:
    std::array<CpuPoint, Capacity> m_points{};
    int m_first = 0;
    int m_size = 0;
};

struct CpuClock {
    int cpu;
    std::optional<double> mhz;
    bool operator==(const CpuClock &) const = default;
};
struct PackageTemperature {
    int package;
    double celsius;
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
    std::optional<double> usage, speedMHz, plainMeanMHz, watts;
    std::optional<CpuClock> busiest, fastest;
    bool noClocks = false, idleMean = false, onlineUnknown = false;
    QList<PackageTemperature> packages;
    std::optional<double> hottestCore;
    QList<int> offline;
    CpuPowerReason powerReason{};
    CpuTemperatureReason temperatureReason{};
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
    void setCoreReadings(const MachineInfo *machine, std::span<const CpuReading> readings, bool regular,
                         std::span<const CpuReading> temperatures);
    void showHistoryThrough(qint64 end);
    bool showingLiveCores() const;
    static int requiredWidth(const QFont &normal, const QFont &small, int cpus);

Q_SIGNALS:
    void coreViewChanged(bool showing);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Contents;
    std::unique_ptr<Contents> d;
    void applyReadings(CpuPageReadings readings, bool refreshPlot);
    void retranslate();
    void applyStaticTexts();
    void apply();
    void refreshVisibleGraph();
};
}
