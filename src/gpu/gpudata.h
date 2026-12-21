// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpu/cpudata.h"

namespace About
{
enum class GpuState { Active, Asleep, Quiet, Gone, Unavailable, Unsupported };
enum class GpuValueState { Fresh, Kept, NoReading, Absent, Failed };
enum class GpuError { None, Denied, Open, Read, Invalid, TooLong, Runtime, Identity };

struct GpuFailure {
    GpuError reason = GpuError::None;
    int error = 0; // Positive errno where available.
};

template<class T = quint64>
struct GpuValue {
    GpuValueState state = GpuValueState::NoReading;
    T value{};
    std::chrono::nanoseconds at{}; // CLOCK_BOOTTIME of acquisition, including for cached metadata.
    GpuFailure failure;
};

struct GpuTemperature : GpuValue<int> {
    CpuTemperatureLimits limits;
    CpuTemperatureState severity = CpuTemperatureState::Normal;
};

enum class IntelSource { Default, Apps, Whole };

struct EngineTotal {
    quint64 value = 0, base = 0;
};
struct EngineTotals {
    EngineTotal render, video;
};
struct HelperTotals {
    quint64 start = 0;
    bool received = false;
    EngineTotals first, latest;
};
struct IntelRequest {
    IntelSource source = IntelSource::Default;
    HelperTotals totals;
    bool keepBaseline = false; // Early i915 page seed, details only.
};

struct GpuSnapshot {
    IntelSource source = IntelSource::Apps;
    QString helperPath;
    bool mayStart = false;
    qsizetype index = -1; // Position in MachineInfo::gpus, including non-PCI entries.
    quint64 generation = 0;
    QString driver;
    GpuState state = GpuState::Unavailable;
    GpuFailure failure;
    CpuSampleTime time{};
    bool crossedSuspend = false;
    qint64 spacingMs = 0; // Minimum nominal spacing between graph readings.
    int videoEngines = 0;

    GpuValue<> usagePercent, videoPercent; // gpu_busy_percent, vcn_busy_percent or gpu_metrics
    GpuValue<> dedicatedUsed, dedicatedTotal, sharedUsed; // mem_info_{vram_used,vram_total,gtt_used}, bytes
    GpuTemperature edge, junction, memory; // tempN_input and tempN_crit, millidegrees rounded to °C
    GpuValue<> powerUw, limitUw; // power1_average or power1_input, power1_cap or power1_cap_default, µW
    bool defaultLimit = false;
    GpuValue<> gpuHz, memoryHz, fanRpm; // freqN_input (sclk, mclk) in Hz and fan1_input in RPM
};

// Sensor and status file operations. Return a descriptor or byte count,
// or negative errno. Each read starts at offset zero. Metadata uses the
// fixture filesystem directly. Overrides must outlive the collector.
class GpuFiles
{
public:
    virtual ~GpuFiles() = default;
    virtual int open(const char *path);
    virtual int openInfo(int process, const char *relative);
    virtual int readLink(int directory, const char *name, char *data, size_t size);
    virtual int read(int fd, char *data, size_t capacity);
    virtual void close(int fd);
};

// One owner on the worker for the window's lifetime. Construction does no I/O.
class GpuCollector
{
public:
    GpuCollector(const SystemPaths &paths, const QList<GpuInfo> &cards,
                 CpuCollector::Clock clock = {}, GpuFiles *files = nullptr);
    ~GpuCollector();

    // Set entering on page entry, resume or card change. A result stays
    // valid until the next successful publication. Cancellation or a bad
    // index returns nullptr and leaves the published snapshot alone.
    const GpuSnapshot *sample(qsizetype index, bool entering = false, std::stop_token stop = {}, const IntelRequest &request = {},
                              bool historyOnly = false);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
}
