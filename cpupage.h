#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>

namespace About
{
struct CpuSnapshot;
struct MachineInfo;

enum class CpuType { Plain, Performance, Efficiency };
struct CpuColumn {
    int cpu = 0;
    CpuType type = CpuType::Plain;
    bool favored = false;
    int package = 0, core = 0, sibling = 0;
    std::optional<double> usage, clockMHz, maxMHz, temperature;
    bool online = true;
};
struct CpuPoint {
    qint64 timeMs = 0;
    std::optional<double> p, e; // Percent of total machine capacity. Missing P marks a break.
    bool breakBefore = false; // First point after a pause or missed interval.
};

class CpuHistory
{
public:
    static constexpr int Capacity = 60;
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
};
struct PackageTemperature {
    int package;
    double celsius;
};
struct CpuPageView {
    QString processor, powerReason, temperatureReason;
    std::optional<double> usage, speedMHz, plainMeanMHz, watts;
    std::optional<CpuClock> busiest, fastest;
    bool reading = false, noClocks = false, idleMean = false, onlineUnknown = false;
    QList<PackageTemperature> packages;
    std::optional<double> hottestCore;
    std::optional<int> cores, threads, pCores, eCores;
    QList<int> favored, offline;
    struct ClockLimits {
        std::optional<double> maxMHz, baseMHz;
    };
    ClockLimits plainClocks, favoredPClocks, otherPClocks, eClocks;
    std::optional<std::array<double, 3>> load;
    std::optional<double> pCapacity; // Online P-thread fraction. Absent on plain CPUs.
    std::optional<qint64> endTimeMs;
    QList<CpuPoint> history;
    QList<CpuColumn> cpus;
};

CpuPageView cpuPageView(const MachineInfo *machine, const CpuSnapshot *sample,
                        std::optional<double> usage, std::optional<double> capacity, bool regular);

class CpuPage final : public QWidget
{
    Q_OBJECT
public:
    explicit CpuPage(QWidget *parent = nullptr, const CpuHistory *history = nullptr);
    ~CpuPage() override;
    void setView(const CpuPageView &view);
    void setSampleView(CpuPageView view, bool refreshPlot, bool retainSpeed);
    static int requiredWidth(const QFont &normal, const QFont &small, int cpus);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Contents;
    std::unique_ptr<Contents> d;
    void applyView(const CpuPageView &view, bool refreshPlot);
    void apply();
    void refreshVisibleGraph();
};
}
