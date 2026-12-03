#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>

namespace About
{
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
struct CpuClock {
    int cpu;
    double mhz;
};
struct PackageTemperature {
    int package;
    double celsius;
};
struct CpuPageView {
    QString processor, powerReason;
    std::optional<double> usage, speedMHz, plainMeanMHz, watts;
    std::optional<CpuClock> busiest, fastest;
    bool noClocks = false, idleMean = false;
    QList<PackageTemperature> packages;
    std::optional<double> hottestCore;
    std::optional<int> cores, threads, pCores, eCores;
    QList<int> favored, offline;
    std::optional<double> maxMHz, maxEMHz, otherPMHz, basePMHz, baseEMHz;
    std::optional<std::array<double, 3>> load;
    std::optional<double> pCapacity; // Online P-thread fraction. Absent on plain CPUs.
    std::optional<qint64> endTimeMs;
    QList<CpuPoint> history;
    QList<CpuColumn> cpus;
};

class CpuPage final : public QWidget
{
    Q_OBJECT
public:
    explicit CpuPage(QWidget *parent = nullptr);
    ~CpuPage() override;
    void setView(const CpuPageView &view);
    static int requiredWidth(const QFont &normal, const QFont &small, int cpus);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Contents;
    std::unique_ptr<Contents> d;
    void apply();
    void refreshVisibleGraph();
};
}
