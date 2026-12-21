// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpudata.h"
#include "gpuhelper.h"
#include "gpuclients_p.h"
#include "data/samplefile_p.h"

#include <QDir>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <type_traits>

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace About
{
int GpuFiles::open(const char *path)
{
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    return fd < 0 ? -errno : fd;
}

int GpuFiles::read(int fd, char *data, size_t capacity)
{
    const auto n = ::pread(fd, data, capacity, 0);
    return n < 0 ? -errno : int(n);
}

void GpuFiles::close(int fd)
{
    ::close(fd);
}

namespace
{
using State = GpuValueState;
using Value = GpuValue<>;
using Detail::number;

CpuSampleTime liveTime()
{
    const auto stamp = [](clockid_t id) {
        timespec t{};
        ::clock_gettime(id, &t);
        return seconds(t.tv_sec) + nanoseconds(t.tv_nsec);
    };
    const auto before = stamp(CLOCK_MONOTONIC);
    const auto boot = stamp(CLOCK_BOOTTIME);
    const auto after = stamp(CLOCK_MONOTONIC);
    return {after, boot, after - before};
}

bool numbered(QByteArrayView name, QByteArrayView prefix)
{
    if (!name.startsWith(prefix) || name.size() == prefix.size())
        return false;
    return std::ranges::all_of(name.sliced(prefix.size()), [](char c) { return c >= '0' && c <= '9'; });
}

struct Batch {
    GpuFiles &io;
    nanoseconds time;
    bool recheck = false;
    bool invalidated = false;
    bool touched = false;
    bool status = false;
};

// Unlike SampleFile::readSensor, keep successful descriptors even in a
// fixture and retry a failed read independently on the next allowed tick.
struct File {
    QByteArray path;
    GpuFiles *owner = nullptr;
    int fd = -1;
    bool absent = false;
    bool worked = false;
    bool failed = false;

    File() = default;
    explicit File(QByteArray name) : path(std::move(name)) {}
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    ~File() { close(); }

    void close()
    {
        if (fd >= 0)
            owner->close(std::exchange(fd, -1));
    }

    Value fail(Batch &batch, GpuError reason, int error = 0)
    {
        close();
        if (worked || (!failed && (error == ENODEV || error == ESTALE)))
            batch.invalidated = true;
        failed = true;
        worked = false;
        if ((reason == GpuError::Open && error == ENOENT) || (error == EOPNOTSUPP && !batch.status)) {
            absent = true;
            return {State::Absent, 0, {}, {}};
        }
        if (reason == GpuError::Read && (error == EPERM || error == EBUSY))
            batch.recheck = true;
        return {State::Failed, 0, {}, {reason, error}};
    }

    Value bytes(Batch &batch, char *buffer, int capacity)
    {
        if (absent || path.isEmpty())
            return {State::Absent, 0, {}, {}};
        if (fd < 0) {
            owner = &batch.io;
            do {
                fd = owner->open(path.constData());
            } while (fd == -EINTR);
            if (fd < 0)
                return fail(batch, fd == -EACCES ? GpuError::Denied : GpuError::Open, -fd);
        }
        int n;
        batch.touched = true;
        do {
            n = owner->read(fd, buffer, capacity);
        } while (n == -EINTR);
        if (n < 0)
            return fail(batch, GpuError::Read, -n);
        if (n >= capacity)
            return fail(batch, GpuError::TooLong);
        return {State::Fresh, quint64(n), batch.time, {}};
    }

    template<class T = quint64>
    GpuValue<T> scalar(Batch &batch, std::type_identity_t<T> maximum = std::numeric_limits<T>::max())
    {
        char data[64];
        auto result = bytes(batch, data, sizeof(data));
        if (result.state == State::Fresh) {
            const auto n = number<T>({data, qsizetype(result.value)});
            if (n && *n <= maximum) {
                worked = true;
                return {State::Fresh, *n, result.at, {}};
            }
            result = fail(batch, GpuError::Invalid);
        }
        return {result.state, 0, {}, result.failure};
    }

    Value video(Batch &batch)
    {
        // Linux gpu_metrics_v1_3, native-endian u16 average_mm_activity
        // at offset 20. Only Sienna Cichlid family producers use this path.
        char data[121];
        auto result = bytes(batch, data, sizeof(data));
        if (result.state != State::Fresh)
            return result;
        if (result.value != 120 || qFromUnaligned<quint16>(data) != 120 || data[2] != 1 || data[3] != 3)
            return fail(batch, GpuError::Invalid);
        result.value = qFromUnaligned<quint16>(data + 20);
        if (result.value > 100) // Includes the unset 0xffff sentinel.
            return fail(batch, GpuError::Invalid);
        worked = true;
        return result;
    }
};

QByteArrayView text(File &file, Batch &batch, char (&data)[64], Value &result)
{
    result = file.bytes(batch, data, sizeof(data));
    return QByteArrayView(data, qsizetype(result.value)).trimmed();
}

enum class Runtime { Active, Unsupported, Missing, Suspended, Suspending, Resuming, Error };

bool sleeping(Runtime status)
{
    return status == Runtime::Suspended || status == Runtime::Suspending || status == Runtime::Resuming;
}

Runtime readStatus(File &file, GpuFiles &io, GpuFailure &failure)
{
    Batch status{io, {}};
    status.status = true;
    char data[64];
    file.absent = false; // A missing PM file may appear later.
    Value result;
    const auto word = text(file, status, data, result);
    if (result.state == State::Absent)
        return Runtime::Missing;
    if (word == "active") return Runtime::Active;
    if (word == "unsupported") return Runtime::Unsupported;
    if (word == "suspended") return Runtime::Suspended;
    if (word == "suspending") return Runtime::Suspending;
    if (word == "resuming") return Runtime::Resuming;
    file.close();
    failure = result.state == State::Failed ? result.failure
        : GpuFailure{word == "error" ? GpuError::Runtime : GpuError::Invalid};
    return Runtime::Error;
}

struct Node {
    dev_t device = 0;
    ino_t inode = 0;
    bool operator==(const Node &) const = default;
};

int identify(const QByteArray &path, Node &node)
{
    struct stat s{};
    if (::stat(path.constData(), &s) < 0)
        return errno;
    node = {s.st_dev, s.st_ino};
    return 0;
}

struct Identity {
    Node pci, drm, renderNode;
    QByteArray driver, card, render;
    bool operator==(const Identity &) const = default;
};

int resolve(const QByteArray &base, const QByteArray &driverPath, const QString &driver, Identity &identity)
{
    int error = identify(base, identity.pci);
    if (error)
        return error;
    char target[4096];
    const auto n = ::readlink(driverPath.constData(), target, sizeof(target));
    if (n < 0)
        return errno;
    if (n == sizeof(target))
        return ENAMETOOLONG;
    identity.driver = QByteArray(target, n);
    if (identity.driver.sliced(identity.driver.lastIndexOf('/') + 1) != driver.toLatin1())
        return ENODEV;
    const auto drm = base + "/drm/";
    if (::access(drm.constData(), R_OK | X_OK) < 0)
        return errno;
    for (const auto &entry : QDir(QFile::decodeName(drm)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto name = QFile::encodeName(entry);
        if (numbered(name, "card")) {
            identity.card = drm + name;
            if (driver == u"amdgpu")
                return identify(identity.card, identity.drm);
        } else if (numbered(name, "renderD")) {
            identity.render = drm + name;
        }
    }
    if (identity.card.isEmpty())
        return ENODEV;
    if (!identity.render.isEmpty() && (error = identify(identity.render, identity.renderNode)))
        return error;
    return identify(identity.card, identity.drm);
}

struct Thermometer {
    File input, critical;
    CpuTemperatureLimits limits;
    bool resolved = false, deferred = false;

    void prepare(Batch &batch)
    {
        if (resolved || deferred || critical.path.isEmpty())
            return;
        const auto v = critical.scalar<int>(batch);
        critical.close();
        resolved = v.state != State::Failed;
        deferred = v.failure.reason == GpuError::Denied || v.failure.reason == GpuError::Invalid
            || v.failure.reason == GpuError::TooLong;
        const int c = int(std::round(double(v.value) / 1000));
        if (c > 15)
            limits = {c - 15, c, CpuTemperatureLimitSource::Derived};
    }

    void sample(Batch &batch, GpuTemperature &out)
    {
        const auto v = input.scalar<int>(batch);
        out.state = v.state;
        out.failure = v.failure;
        out.at = v.at;
        out.limits = limits;
        if (v.state == State::Fresh) {
            out.value = int(std::round(double(v.value) / 1000));
            out.severity = limits.state(out.value);
        }
    }
};

struct Hwmon {
    QByteArray dir;
    Node node;
    Thermometer edge, junction, memory;
    File gpuClock, memoryClock, fan, average, input, cap, defaultCap;
    GpuFailure lookupError;

    std::vector<std::unique_ptr<File>> names, pending;

    bool readLabel(File &source, Batch &batch)
    {
        char data[64];
        Value v;
        const auto word = text(source, batch, data, v);
        source.close();
        if (v.state == State::Failed) {
            lookupError = v.failure;
            return false;
        }
        const auto prefix = source.path.chopped(6);
        if (QByteArrayView(prefix).sliced(dir.size()).startsWith("temp")) {
            auto *sensor = word == "edge" ? &edge : word == "junction" ? &junction : word == "mem" ? &memory : nullptr;
            if (sensor) {
                sensor->input.path = prefix + "_input";
                sensor->critical.path = prefix + "_crit";
            }
        } else if (word == "sclk" || word == "mclk") {
            (word == "sclk" ? gpuClock : memoryClock).path = prefix + "_input";
        }
        return true;
    }

    void retryLabels(Batch &batch)
    {
        if (pending.empty())
            return;
        lookupError = {};
        std::erase_if(pending, [&](auto &source) { return readLabel(*source, batch); });
    }

    void discover(const QByteArray &base)
    {
        const auto parent = base + "/hwmon/";
        if (::access(parent.constData(), R_OK | X_OK) < 0) {
            if (errno != ENOENT)
                lookupError = {errno == EACCES ? GpuError::Denied : GpuError::Open, errno};
            return;
        }
        for (const auto &item : QDir(QFile::decodeName(parent)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const auto name = QFile::encodeName(item);
            if (numbered(name, "hwmon"))
                names.push_back(std::make_unique<File>(parent + name + "/name"));
        }
    }

    void bind(Batch &batch)
    {
        // Retry only the names that could not be read. Never borrow a
        // sensor from another hwmon on the same PCI device.
        if (names.empty())
            return;
        lookupError = {};
        std::erase_if(names, [&](auto &driver) {
            char data[64];
            Value v;
            const auto word = text(*driver, batch, data, v);
            if (v.state == State::Failed) {
                lookupError = v.failure;
                return false;
            }
            if (word == "amdgpu")
                dir = driver->path.chopped(4);
            return true;
        });
        if (dir.isEmpty())
            return;
        names.clear();
        lookupError = {};
        identify(dir, node);
        fan.path = dir + "fan1_input";
        average.path = dir + "power1_average";
        input.path = dir + "power1_input";
        cap.path = dir + "power1_cap";
        defaultCap.path = dir + "power1_cap_default";
        if (::access(dir.constData(), R_OK | X_OK) < 0) {
            lookupError = {errno == EACCES ? GpuError::Denied : GpuError::Open, errno};
            return;
        }
        const auto labels = QDir(QFile::decodeName(dir)).entryList({u"*_label"_s}, QDir::Files);
        for (const auto &label : labels) {
            const auto file = QFile::encodeName(label);
            const auto prefix = file.chopped(6);
            if (numbered(prefix, "temp") || numbered(prefix, "freq"))
                pending.push_back(std::make_unique<File>(dir + file));
        }
    }

    void live(Batch &batch, GpuSnapshot &out, bool power)
    {
        edge.sample(batch, out.edge);
        junction.sample(batch, out.junction);
        memory.sample(batch, out.memory);
        out.powerUw.state = State::Absent;
        if (power) {
            out.powerUw = average.scalar(batch);
            if (out.powerUw.state == State::Absent)
                out.powerUw = input.scalar(batch);
        }
        out.gpuHz = gpuClock.scalar(batch);
        out.memoryHz = memoryClock.scalar(batch);
        out.fanRpm = fan.scalar(batch);
        if (lookupError.reason != GpuError::None) {
            const auto mark = [&](auto &v) {
                if (v.state == State::Absent) {
                    v.state = State::Failed;
                    v.failure = lookupError;
                }
            };
            mark(out.edge);
            mark(out.junction);
            mark(out.memory);
            mark(out.gpuHz);
            mark(out.memoryHz);
            if (dir.isEmpty()) {
                mark(out.fanRpm);
                if (power)
                    mark(out.powerUw);
            }
        }
    }

    void limit(Batch &batch, GpuSnapshot &out)
    {
        if (dir.isEmpty() && lookupError.reason != GpuError::None) {
            out.limitUw = {State::Failed, 0, {}, lookupError};
            return;
        }
        out.limitUw = cap.scalar(batch);
        if (out.limitUw.value)
            return;
        const auto fallback = defaultCap.scalar(batch);
        if (fallback.value) {
            out.defaultLimit = true;
            out.limitUw = fallback;
        } else if (fallback.state == State::Failed || out.limitUw.state == State::Absent) {
            out.limitUw = fallback;
        }
        if (out.limitUw.state == State::Fresh && !out.limitUw.value)
            out.limitUw = {State::Failed, 0, {}, {GpuError::Invalid}};
    }
};

struct Sensors {
    File usage, video, vram, total, shared, metrics;
    File major, minor, revision;
    Value capacity;
    State sleepingVideo = State::NoReading;
    bool binary = false, checkedVersion = false;
    GpuFailure versionError;
    int metricsError = 0;
    std::unique_ptr<Hwmon> hw;
    std::vector<std::unique_ptr<File>> connectors;

    explicit Sensors(const QByteArray &base)
        : usage(base + "/gpu_busy_percent"), video(base + "/vcn_busy_percent"),
          vram(base + "/mem_info_vram_used"), total(base + "/mem_info_vram_total"),
          shared(base + "/mem_info_gtt_used"), metrics(base + "/gpu_metrics")
    {
        const auto gc = base + "/ip_discovery/die/0/GC/0/";
        major.path = gc + "major";
        minor.path = gc + "minor";
        revision.path = gc + "revision";
        Node node;
        metricsError = identify(metrics.path, node); // No power probes without this file (#209).
        video.absent = identify(video.path, node) == ENOENT;
    }

    void listConnectors(const QByteArray &card)
    {
        connectors.clear();
        const QDir dir(QFile::decodeName(card));
        for (const auto &name : dir.entryList({dir.dirName() + u"-*"_s}, QDir::Dirs))
            connectors.push_back(std::make_unique<File>(card + "/" + QFile::encodeName(name) + "/status"));
    }

    bool connected(Batch &batch)
    {
        char data[64];
        Value result;
        for (const auto &connector : connectors) {
            if (text(*connector, batch, data, result) == "connected")
                return true;
        }
        return false;
    }

    void prepare(const QByteArray &base, Batch &batch)
    {
        if (!hw) {
            hw = std::make_unique<Hwmon>();
            hw->discover(base);
        }
        hw->bind(batch);
        hw->retryLabels(batch);
        hw->edge.prepare(batch);
        hw->junction.prepare(batch);
        hw->memory.prepare(batch);
        if (capacity.state != State::Fresh && capacity.state != State::Absent) {
            capacity = total.scalar(batch);
            total.close();
        }
        if (metricsError && metricsError != ENOENT) {
            Node node;
            metricsError = identify(metrics.path, node);
        }
        if (video.absent && !metricsError && !checkedVersion) {
            const auto a = major.scalar(batch), b = minor.scalar(batch), c = revision.scalar(batch);
            major.close();
            minor.close();
            revision.close();
            versionError = a.state == State::Failed ? a.failure : b.state == State::Failed ? b.failure : c.failure;
            checkedVersion = versionError.reason == GpuError::None;
            binary = a.value == 10 && b.value == 3 && c.state == State::Fresh
                && (c.value == 0 || c.value == 2 || c.value == 4 || c.value == 5);
        }
    }

    void live(Batch &batch, GpuSnapshot &out, bool historyOnly)
    {
        out.dedicatedTotal = capacity;
        if (!historyOnly)
            out.sharedUsed = shared.scalar(batch);
        out.dedicatedUsed = vram.scalar(batch);
        out.usagePercent = usage.scalar(batch, 100);
        if (!binary) {
            out.videoPercent = video.scalar(batch, 100);
            if (video.absent && versionError.reason != GpuError::None)
                out.videoPercent = {State::Failed, 0, {}, versionError};
        }
        if (!historyOnly)
            hw->live(batch, out, !metricsError);
        if (metricsError && metricsError != ENOENT) {
            Value error{State::Failed, 0, {}, {metricsError == EACCES ? GpuError::Denied : GpuError::Open, metricsError}};
            if (!historyOnly)
                out.powerUw = error;
            if (video.absent)
                out.videoPercent = error;
        }
        // Only a reading or confirmed absence establishes support for this card.
        if (out.videoPercent.state == State::Fresh || out.videoPercent.state == State::Absent)
            sleepingVideo = out.videoPercent.state;
    }
};

void keep(GpuSnapshot &out, const GpuSnapshot &last)
{
    const auto copy = [](auto &value, const auto &previous) {
        value = previous;
        if (value.state == State::Fresh)
            value.state = State::Kept;
    };
    copy(out.usagePercent, last.usagePercent);
    copy(out.videoPercent, last.videoPercent);
    copy(out.dedicatedUsed, last.dedicatedUsed);
    copy(out.dedicatedTotal, last.dedicatedTotal);
    copy(out.sharedUsed, last.sharedUsed);
    copy(out.edge, last.edge);
    copy(out.junction, last.junction);
    copy(out.memory, last.memory);
    copy(out.powerUw, last.powerUw);
    copy(out.limitUw, last.limitUw);
    copy(out.gpuHz, last.gpuHz);
    copy(out.memoryHz, last.memoryHz);
    copy(out.fanRpm, last.fanRpm);
    out.defaultLimit = last.defaultLimit;
}

bool low(const GpuSnapshot &out)
{
    const auto idle = [](const Value &v) { return v.state == State::Fresh && v.value <= 5; };
    return idle(out.usagePercent) && (idle(out.videoPercent) || out.videoPercent.state == State::Absent);
}

struct Quiet {
    File control, delay;
    std::optional<nanoseconds> lastEnd, since;
    nanoseconds length{}, longestGap{}, gapEnded{}, previousGap{};
    int lows = 0;

    explicit Quiet(const QByteArray &base)
        : control(base + "/power/control"), delay(base + "/power/autosuspend_delay_ms") {}

    void reset()
    {
        length = longestGap = previousGap = 0ns;
        lastEnd.reset();
        since.reset();
        lows = 0;
    }

    bool waiting(nanoseconds now, bool entering)
    {
        // Cancellation can leave an expired window without a subsequent read.
        if (entering && !lastEnd)
            reset();
        if (!lastEnd || length == 0ns)
            return false;
        if (now - *lastEnd < length)
            return true;
        // A completed deliberate window allows another immediately on low.
        // Returning from an absence instead starts a new streak.
        if (entering)
            lows = 0;
        length = 0ns;
        since = now;
        longestGap = previousGap = 0ns;
        lastEnd.reset();
        return false;
    }

    bool canSleep(Sensors &sensors, GpuFiles &io)
    {
        Batch policy{io, {}};
        char data[64];
        Value result;
        control.absent = false;
        return text(control, policy, data, result) != "on" && !sensors.connected(policy);
    }

    void finish(nanoseconds start, nanoseconds end, bool isLow, Sensors &sensors,
                const QByteArray &card, GpuFiles &io)
    {
        const auto gap = lastEnd ? start - *lastEnd : 0ns;
        lastEnd = end;
        if (!since)
            since = start;
        if (gap >= longestGap) {
            longestGap = gap;
            gapEnded = start;
        }
        lows = isLow ? std::min(3, lows + 1) : 0;
        const auto priorGap = std::exchange(previousGap, gap);
        if (lows < 3 && end - *since < 120s)
            return;

        Batch policy{io, {}};
        char data[64];
        Value result;
        if (!canSleep(sensors, io))
            return;
        delay.absent = false;
        const auto ms = number<int>(text(delay, policy, data, result)).value_or(5000);
        if (ms < 0)
            return;
        sensors.listConnectors(card); // Docks may add connectors after discovery.
        if (sensors.connected(policy))
            return;
        const auto window = milliseconds(qint64(ms) + ms / 4 + 50);
        // Delay is only read when a window would be due. Account for gaps
        // retroactively, including one between the first and second low.
        if (longestGap >= window) {
            since = gapEnded;
            longestGap = 0ns;
            if (gap >= window)
                lows = isLow ? 1 : 0;
            else if (priorGap >= window)
                lows = std::min(lows, 2);
            if (lows < 3 && end - *since < 120s)
                return;
        }
        length = window;
    }
};

struct Intel {
    using VideoSource = Detail::GpuClients::VideoSource;
    Detail::GpuClients clients;
    File activeTime, frequency, requested;
    IntelSource source = IntelSource::Default;
    bool memoryDue = true;
    quint64 run = 0;
    EngineTotals baseline;

    void readings(GpuSnapshot &out, const HelperTotals &totals)
    {
        if (!totals.received) {
            // Starting is not a baseline. The first i915 line may arrive
            // after several ticks (including a sleeping tick).
            run = 0;
            out.state = GpuState::Active;
            out.usagePercent = out.videoPercent = {};
            return;
        }
        if (run != totals.start) {
            run = totals.start;
            baseline = totals.first;
        }
        if (totals.latest.render.base == baseline.render.base
            && totals.latest.video.base == baseline.video.base) {
            out.state = GpuState::Quiet;
            return;
        }
        out.state = GpuState::Active;
        const auto rate = [&](EngineTotal current, EngineTotal old) -> Value {
            if (current.base <= old.base || current.value < old.value)
                return {};
            const auto percent = 100.0 * double(current.value - old.value) / double(current.base - old.base);
            return {State::Fresh, quint64(qRound64(std::min(100.0, percent))), out.time.boottime, {}};
        };
        out.usagePercent = rate(totals.latest.render, baseline.render);
        out.videoPercent = rate(totals.latest.video, baseline.video);
        baseline = totals.latest;
    }
    std::optional<quint64> activeAtScan;
    std::optional<nanoseconds> started, lastRead;
    milliseconds window{};
    bool discovered = false;
    const bool xe;

    Intel(const QByteArray &base, const QByteArray &proc, bool isXe)
        : clients(proc, base.sliced(base.lastIndexOf('/') + 1), isXe),
          activeTime(base + "/power/runtime_active_time"), xe(isXe) {}

    void reset()
    {
        clients.reset();
        activeAtScan.reset();
    }

    void discover(const QByteArray &base, const Identity &id, Batch &batch)
    {
        if (discovered)
            return;
        const auto node = [&](const QByteArray &dir) -> std::optional<dev_t> {
            if (dir.isEmpty())
                return {};
            File dev(dir + "/dev");
            char data[64];
            Value result;
            const auto pair = text(dev, batch, data, result);
            const auto split = pair.indexOf(':');
            if (split < 0)
                return {};
            const auto major = number<unsigned>(pair.first(split));
            const auto minor = number<unsigned>(pair.sliced(split + 1));
            if (!major || !minor)
                return {};
            return makedev(*major, *minor);
        };
        clients.nodes = {node(id.card), node(id.render)};
        discovered = clients.nodes[0] && (id.render.isEmpty() || clients.nodes[1]);

        int videoCount = 0;
        const auto engines = [&](const QByteArray &path, bool &graphics) {
            if (::access(path.constData(), R_OK | X_OK) < 0)
                return false;
            const auto list = QDir(QFile::decodeName(path)).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const auto &name : list) {
                const auto engine = name.toLatin1();
                if (xe ? engine == "vcs" : numbered(engine, "vcs"))
                    ++videoCount;
                graphics |= engine == "rcs" || engine == "ccs";
            }
            return true;
        };
        if (!xe) {
            bool graphics = false;
            if (engines(id.card + "/engine", graphics)) {
                clients.videoSource = videoCount ? VideoSource::Present : VideoSource::Absent;
                // i915 exposes one vcsN directory per engine, even without clients.
                clients.videoEngines = videoCount;
            }
            Node gt;
            const bool legacy = identify(id.card + "/gt", gt) == ENOENT;
            frequency.path = id.card + (legacy ? "/gt_act_freq_mhz" : "/gt/gt0/rps_act_freq_mhz");
            requested.path = id.card + (legacy ? "/gt_cur_freq_mhz" : "/gt/gt0/rps_cur_freq_mhz");
        } else {
            const auto tile = base + "/tile0/";
            bool known = true, any = false;
            for (const auto &name : QDir(QFile::decodeName(tile)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (!numbered(name.toLatin1(), "gt"))
                    continue;
                any = true;
                const auto gt = tile + name.toLatin1();
                bool graphics = false;
                known &= engines(gt + "/engines", graphics);
                if (graphics && frequency.path.isEmpty()) {
                    frequency.path = gt + "/freq0/act_freq";
                    requested.path = gt + "/freq0/cur_freq";
                }
            }
            if (any && known)
                clients.videoSource = videoCount ? VideoSource::Present : VideoSource::Absent;
        }
    }

    void describe(GpuSnapshot &out) const
    {
        out.spacingMs = source == IntelSource::Whole ? 1000 : std::max<qint64>(2000, window.count());
        out.videoEngines = clients.videoEngines;
        out.dedicatedUsed.state = out.dedicatedTotal.state = out.memoryHz.state = State::Absent;
        out.edge.state = out.junction.state = out.memory.state = State::Absent;
        out.powerUw.state = out.limitUw.state = out.fanRpm.state = State::Absent;
        if (clients.videoSource == VideoSource::Absent)
            out.videoPercent.state = State::Absent;
        if (source == IntelSource::Apps && clients.unsupported && out.state != GpuState::Unavailable && out.state != GpuState::Gone)
            out.state = GpuState::Unsupported;
    }

    void sleep(GpuSnapshot &out)
    {
        if (xe)
            reset();
        out.state = GpuState::Asleep;
        out.usagePercent = {State::Fresh, 0, out.time.boottime, {}};
        out.videoPercent = clients.videoEngines ? out.usagePercent : Value{};
        out.gpuHz = out.sharedUsed = {};
        describe(out);
    }

    void policy(Quiet &quiet, GpuFiles &io, Runtime runtime)
    {
        window = 0ms;
        if (!xe || runtime != Runtime::Active)
            return;
        Batch batch{io, {}};
        Value value;
        char data[64];
        quiet.control.absent = quiet.delay.absent = false;
        if (text(quiet.control, batch, data, value) == "on")
            return;
        const auto ms = number<int>(text(quiet.delay, batch, data, value)).value_or(1000);
        if (ms >= 0)
            window = milliseconds(qint64(ms) + ms / 4 + 50);
    }
};

// Keep the gate next to the actual reads. A failed or cancelled attempt
// still buys xe its entire quiet window, measured from the end.
struct IntelRead {
    Intel &intel;
    File &status;
    Runtime &runtime;
    GpuFiles &io;
    GpuFailure &failure;
    std::stop_token stop;
    bool touched = false;

    bool allowed()
    {
        if (intel.xe) {
            runtime = readStatus(status, io, failure);
            if (sleeping(runtime) || runtime == Runtime::Error)
                return false;
        }
        if (stop.stop_requested())
            return false;
        touched = true;
        return true;
    }
};

void readClock(GpuSnapshot &out, IntelRead &gate, Batch &batch)
{
    auto &gpu = gate.intel;
    if (gpu.frequency.path.isEmpty() || !gate.allowed())
        return;
    constexpr auto maximum = UINT64_MAX / 1000000;
    out.gpuHz = gpu.frequency.scalar(batch, maximum);
    if (out.gpuHz.state == State::Fresh && !out.gpuHz.value && gate.allowed()) {
        const auto requested = gpu.requested.scalar(batch, maximum);
        if (requested.state == State::Fresh)
            out.gpuHz = requested;
    }
    out.gpuHz.value *= 1000000;
}

struct Device {
    std::optional<QString> helperPath;
    std::unique_ptr<Intel> intel;
    QByteArray base, driverPath;
    File status;
    Identity id;
    quint64 generation = 1;
    std::unique_ptr<Sensors> sensors;
    Quiet quiet;
    std::optional<Runtime> previous;
    std::optional<CpuSampleTime> lastTime;
    std::optional<nanoseconds> lastLimit;
    GpuSnapshot last;
    bool check = true, checkHwmon = false, due = true, gone = false;

    explicit Device(QByteArray path) : base(std::move(path)), driverPath(base + "/driver"), status(base + "/power/runtime_status"), quiet(base) {}

    void invalidate()
    {
        if (!gone && !id.card.isEmpty())
            ++generation;
        id = {};
        status.close();
        sensors.reset();
        intel.reset();
        last = {};
        lastLimit.reset();
        due = true;
        quiet.control.close();
        quiet.delay.close();
        quiet.reset();
    }

    bool verify(GpuSnapshot &out, Runtime &runtime, GpuFiles &io)
    {
        // A driver can disappear even when both status reads say suspended.
        // Compare cached paths first, without listing directories on repeats.
        if (!id.card.isEmpty()) {
            Node pci, drm, render;
            char target[4096];
            const auto n = ::readlink(driverPath.constData(), target, sizeof(target));
            if (n > 0 && n < ssize_t(sizeof(target)) && QByteArrayView(target, n) == id.driver
                && !identify(base, pci) && pci == id.pci && !identify(id.card, drm) && drm == id.drm
                && (id.render.isEmpty() || (!identify(id.render, render) && render == id.renderNode))) {
                check = false;
                checkHwmon = true;
                return true;
            }
        }
        Identity current;
        const int error = resolve(base, driverPath, out.driver, current);
        if (error) {
            check = true;
            if (error == ENODEV || error == ENOENT || error == ENOTDIR) {
                invalidate();
                gone = true;
                out.state = GpuState::Gone;
            }
            out.failure = {GpuError::Identity, error};
            return false;
        }
        if (!id.card.isEmpty() && current != id) {
            invalidate();
            // The first status may have come from the old directory.
            out.failure = {};
            runtime = readStatus(status, io, out.failure);
        }
        id = std::move(current);
        check = gone = false;
        checkHwmon = true;
        return true;
    }

    void inactive(GpuSnapshot &out, Runtime runtime)
    {
        quiet.lows = 0;
        due = true;
        // A pending suspend or status error can still return to the same window.
        if (runtime == Runtime::Suspended || runtime == Runtime::Resuming) {
            quiet.reset();
            last = {};
        }
        if (sleeping(runtime)) {
            out.state = GpuState::Asleep;
            out.usagePercent = {State::Fresh, 0, out.time.boottime, {}};
            if (sensors) {
                out.videoPercent.state = sensors->sleepingVideo;
                if (out.videoPercent.state == State::Fresh)
                    out.videoPercent.at = out.time.boottime;
            }
        } else {
            out.state = GpuState::Unavailable;
        }
    }

    void sampleIntel(GpuSnapshot &out, GpuFiles &io, const CpuCollector::Clock &clock,
                     Runtime runtime, bool entering, std::stop_token stop, const IntelRequest &request, bool historyOnly)
    {
        const auto &totals = request.totals;
        auto &gpu = *intel;
        const bool whole = out.source == IntelSource::Whole;
        const bool unlocked = whole && totals.received;
        if (gpu.source != out.source) {
            gpu.reset();
            gpu.source = out.source;
            gpu.run = 0;
            gpu.baseline = {};
            last = {};
            entering = true;
        }
        if (whole) {
            out.spacingMs = 1000;
            // Changing cadence also sends a Seed, but the same running
            // helper still owns this visit and its memory deadline.
            gpu.memoryDue |= (entering && !totals.start) || out.crossedSuspend || sleeping(runtime) || runtime == Runtime::Error;
            if (sleeping(runtime) || out.crossedSuspend || runtime == Runtime::Error) {
                gpu.run = totals.received ? totals.start : 0;
                gpu.baseline = totals.latest;
            }
        }
        const auto start = out.time.monotonic;
        const auto boot = out.time.boottime;
        auto &clients = gpu.clients;
        if (out.crossedSuspend || runtime == Runtime::Error
            || (!whole && entering && clients.intervalStart && start - *clients.intervalStart > 7500ms + gpu.window)) {
            gpu.reset();
            last = {};
        }
        if (runtime == Runtime::Error)
            return;
        const bool asleep = sleeping(runtime);
        if (historyOnly) {
            // Only Whole card on i915 reaches here.
            if (asleep) {
                gpu.sleep(out);
            } else {
                Batch batch{io, boot};
                gpu.discover(base, id, batch);
                gpu.readings(out, totals);
                gpu.describe(out);
            }
            // A return before the next helper line reuses these two values.
            // A quiet tick has no newer readings of its own.
            if (out.state != GpuState::Quiet) {
                last.usagePercent = out.usagePercent;
                last.videoPercent = out.videoPercent;
            }
            return;
        }
        const bool windowOpen = unlocked || !gpu.lastRead || boot - *gpu.lastRead >= gpu.window;
        const bool dueNow = windowOpen && (!gpu.started || boot - *gpu.started >=
            (whole && !gpu.memoryDue ? 9700ms : 1700ms));
        Batch batch{io, boot};
        std::optional<quint64> active;
        if (!whole && !gpu.xe && (runtime == Runtime::Suspended || (!asleep && dueNow))) {
            // Read before walking. A wake during the walk will then cause
            // another baseline refresh rather than a shortened interval.
            gpu.activeTime.absent = false;
            const auto stamp = gpu.activeTime.scalar(batch);
            if (stamp.state == State::Fresh)
                active = stamp.value;
        }
        if (asleep) {
            gpu.sleep(out);
            last = out;
            if (whole || gpu.xe || runtime != Runtime::Suspended)
                return;
            if (!active) {
                gpu.reset();
                return;
            }
            if (active == gpu.activeAtScan) {
                clients.intervalStart = start;
                return;
            }
            if (!dueNow)
                return;
        } else if (!windowOpen || (!whole && (!dueNow
                   || (!gpu.xe && clients.intervalStart && start - *clients.intervalStart < 400ms)))) {
            out.state = GpuState::Quiet;
            keep(out, last);
            if (!gpu.xe) {
                IntelRead gate{gpu, status, runtime, io, out.failure, stop};
                readClock(out, gate, batch);
            }
            gpu.describe(out);
            return;
        }

        gpu.discover(base, id, batch);
        gpu.policy(quiet, io, runtime);
        IntelRead gate{gpu, status, runtime, io, out.failure, stop};
        GpuFailure failure;
        if (dueNow)
            failure = gpu.discovered ? clients.scan(io, stop, [&gate] { return gate.allowed(); })
                                      : GpuFailure{GpuError::Identity};
        if (!asleep && !sleeping(runtime) && runtime != Runtime::Error && !stop.stop_requested()
            && (!gpu.xe || unlocked || dueNow))
            readClock(out, gate, batch);
        if (gpu.xe && gate.touched)
            gpu.lastRead = clock().boottime;
        if (stop.stop_requested())
            return;
        // A walk can span a removal. Never publish a mixture of generations.
        const auto before = generation;
        if (!verify(out, runtime, io) || before != generation) {
            out.gpuHz = {};
            if (out.state != GpuState::Gone) {
                out.state = GpuState::Unavailable;
                out.failure = {GpuError::Identity, ESTALE};
            }
            return;
        }
        if (runtime == Runtime::Error) {
            gpu.reset();
            last = {};
            return;
        }
        if (!asleep && sleeping(runtime)) {
            gpu.memoryDue = true;
            gpu.run = totals.received ? totals.start : 0;
            gpu.baseline = totals.latest;
            gpu.sleep(out);
            last = out;
            return;
        }
        if (stop.stop_requested())
            return;
        if (whole) {
            const auto hz = out.gpuHz;
            keep(out, last);
            if (!gpu.xe || unlocked || dueNow)
                out.gpuHz = hz;
            if (dueNow) {
                gpu.started = boot;
                gpu.memoryDue = false;
                if (failure.reason == GpuError::None) {
                    GpuSnapshot memory;
                    memory.time = out.time;
                    clients.commit(memory);
                    out.sharedUsed = memory.sharedUsed;
                } else {
                    out.sharedUsed = {State::Failed, 0, {}, failure};
                }
            }
            // keep() already restored the last usage and video. Leave the
            // cumulative helper totals for the next real point.
            if (request.keepBaseline && !gpu.xe && !out.crossedSuspend && gpu.run == totals.start)
                out.state = GpuState::Quiet;
            else
                gpu.readings(out, totals);
            gpu.describe(out);
            last = out;
            return;
        }
        gpu.started = boot;
        if (failure.reason == GpuError::None) {
            clients.commit(out);
            gpu.activeAtScan = active;
        } else {
            out.usagePercent = out.videoPercent = out.sharedUsed = {State::Failed, 0, {}, failure};
        }
        if (asleep)
            gpu.sleep(out);
        else {
            out.state = GpuState::Active;
            gpu.describe(out);
        }
        last = out;
    }

    void sample(GpuSnapshot &out, GpuFiles &io, const CpuCollector::Clock &clock, const SystemPaths &paths,
                bool entering, std::stop_token stop, const IntelRequest &request, bool historyOnly)
    {
        const auto start = out.time.monotonic;
        const bool amd = out.driver == u"amdgpu";
        if (!amd)
            out.spacingMs = intel ? std::max<qint64>(2000, intel->window.count()) : 2000;
        if (lastTime && sampleCrossedSuspend(*lastTime, out.time)) {
            out.crossedSuspend = true;
            quiet.reset();
            last = {};
            due = true;
        }
        due |= entering || !lastLimit || start - *lastLimit >= 60s;
        check |= entering;
        auto runtime = readStatus(status, io, out.failure);
        if (stop.stop_requested())
            return;
        if (check || previous != runtime || sleeping(runtime) || runtime == Runtime::Missing || runtime == Runtime::Error) {
            if (!verify(out, runtime, io))
                return;
        }
        if (stop.stop_requested())
            return;
        previous = runtime;
        if (!amd) {
            if (!intel)
                intel = std::make_unique<Intel>(base, QFile::encodeName(paths.path(u"proc"_s)), out.driver == u"xe");
            sampleIntel(out, io, clock, runtime, entering, stop, request, historyOnly);
            if (out.source == IntelSource::Whole && !request.totals.start && !stop.stop_requested()
                && (out.state == GpuState::Active || out.state == GpuState::Quiet)) {
                GpuFailure error;
                const auto finalStatus = readStatus(status, io, error);
                out.mayStart = !sleeping(finalStatus) && finalStatus != Runtime::Error;
            }
            return;
        }
        if (historyOnly && (sleeping(runtime) || runtime == Runtime::Error)) {
            // No zero point for sleeping AMD cards off page.
            if (runtime == Runtime::Suspended || runtime == Runtime::Resuming)
                quiet.reset();
            due = true;
            return;
        }
        if (sleeping(runtime) || runtime == Runtime::Error) {
            inactive(out, runtime);
            return;
        }
        out.state = GpuState::Active;
        if (!historyOnly && runtime == Runtime::Active && quiet.waiting(start, entering)) {
            out.state = GpuState::Quiet;
            keep(out, last);
            return;
        }
        if (!historyOnly && runtime != Runtime::Active) {
            quiet.length = 0ns;
            quiet.lows = 0;
        }
        if (stop.stop_requested())
            return;
        Batch batch{io, out.time.boottime};
        if (!sensors) {
            sensors = std::make_unique<Sensors>(base);
            sensors->listConnectors(id.card);
        }
        auto &s = *sensors;
        if (historyOnly && runtime == Runtime::Active && quiet.canSleep(s, io)) {
            out.state = GpuState::Unavailable;
            return;
        }
        if (!historyOnly && checkHwmon && s.hw) {
            Node current;
            if (s.hw->dir.isEmpty() || identify(s.hw->dir, current) || s.hw->node != current) {
                s.hw.reset();
                due = true;
            } else {
                // Retry denied or malformed limits on the same hwmon too.
                s.hw->edge.deferred = s.hw->junction.deferred = s.hw->memory.deferred = false;
            }
        }
        if (!historyOnly || !s.hw) {
            checkHwmon = false;
            const bool missingHwmon = !s.hw || s.hw->dir.isEmpty();
            s.prepare(base, batch);
            due |= missingHwmon && !s.hw->dir.isEmpty();
        }
        if (!stop.stop_requested() && s.binary)
            out.videoPercent = s.metrics.video(batch);
        if (!stop.stop_requested())
            s.live(batch, out, historyOnly);
        if (historyOnly && batch.touched) {
            quiet.lastEnd = clock().monotonic;
            quiet.length = 0ns;
        }
        if (!historyOnly && !stop.stop_requested()) {
            if (s.metricsError) {
                out.limitUw = out.powerUw;
            } else if (due) {
                s.hw->limit(batch, out);
            } else {
                out.limitUw = last.limitUw;
                out.defaultLimit = last.defaultLimit;
            }
        }
        check |= batch.invalidated;
        if (!stop.stop_requested() && batch.recheck) {
            // EBUSY can mean reset or sleep (#226). Apply the status
            // table once per batch. Never publish a partial asleep tick.
            GpuFailure failure;
            const auto after = readStatus(status, io, failure);
            if (after != runtime) {
                runtime = after;
                check = true;
                GpuSnapshot fresh;
                fresh.index = out.index;
                fresh.driver = out.driver;
                fresh.time = out.time;
                fresh.crossedSuspend = out.crossedSuspend;
                fresh.failure = failure;
                if (!stop.stop_requested() && !verify(fresh, runtime, io)) {
                    out = fresh;
                    return;
                }
                if (sleeping(runtime) || runtime == Runtime::Error) {
                    if (!historyOnly)
                        inactive(fresh, runtime);
                    out = fresh;
                    return;
                }
                if (!sensors) {
                    fresh.failure = {GpuError::Identity, ESTALE};
                    out = fresh;
                    return;
                }
            }
        }
        if (historyOnly)
            return;
        const auto end = clock().monotonic;
        if (batch.touched && runtime == Runtime::Active)
            quiet.finish(start, end, low(out), s, id.card, io);
        if (stop.stop_requested())
            return;
        if (due && !s.metricsError) {
            lastLimit = start;
            due = false;
        }
        last = out;
    }
};
}

struct GpuCollector::Data {
    SystemPaths paths;
    QList<GpuInfo> cards;
    CpuCollector::Clock clock;
    GpuFiles system;
    GpuFiles *files;
    std::vector<std::unique_ptr<Device>> devices;
    GpuSnapshot published;

    Data(const SystemPaths &paths, const QList<GpuInfo> &cards, CpuCollector::Clock clock, GpuFiles *files)
        : paths(paths), cards(cards), clock(clock ? std::move(clock) : CpuCollector::Clock(liveTime)),
          files(files ? files : &system), devices(cards.size()) {}
};

GpuCollector::GpuCollector(const SystemPaths &paths, const QList<GpuInfo> &cards, CpuCollector::Clock clock, GpuFiles *files)
    : d(std::make_unique<Data>(paths, cards, std::move(clock), files)) {}

GpuCollector::~GpuCollector() = default;

const GpuSnapshot *GpuCollector::sample(qsizetype index, bool entering, std::stop_token stop, const IntelRequest &request,
                                        bool historyOnly)
{
    if (stop.stop_requested() || index < 0 || index >= d->cards.size())
        return nullptr;
    const auto &card = d->cards.at(index);
    if (historyOnly && card.driver != u"amdgpu"
        && (card.driver != u"i915" || request.source != IntelSource::Whole))
        return nullptr;
    GpuSnapshot next;
    next.index = index;
    next.driver = card.driver;
    next.time = d->clock();
    if (card.pciAddress.isEmpty() || card.pciAddress.contains(u'/')
        || (card.driver != u"amdgpu" && card.driver != u"i915" && card.driver != u"xe")) {
        next.state = GpuState::Unsupported;
    } else {
        auto &device = d->devices[index];
        if (!device)
            device = std::make_unique<Device>(QFile::encodeName(d->paths.path(u"sys/bus/pci/devices/"_s + card.pciAddress)));
        if (stop.stop_requested())
            return nullptr;
        if (card.driver != u"amdgpu") {
            if (!device->helperPath)
                device->helperPath = findGpuHelper(d->paths, card.driver == u"xe");
            next.helperPath = *device->helperPath;
            if (!next.helperPath.isEmpty() && (request.source == IntelSource::Whole
                || (request.source == IntelSource::Default && card.driver == u"i915")))
                next.source = IntelSource::Whole;
        }
        // Missing helper is a result for the menu, never permission to scan.
        if (!historyOnly || card.driver == u"amdgpu" || next.source == IntelSource::Whole)
            device->sample(next, *d->files, d->clock, d->paths, entering, stop, request, historyOnly);
        if (stop.stop_requested())
            return nullptr;
        next.generation = device->generation;
        device->lastTime = next.time;
    }
    d->published = std::move(next);
    return &d->published;
}
}
