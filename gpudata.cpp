// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpudata.h"
#include "samplefile_p.h"

#include <QDir>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sys/stat.h>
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
    Node pci, drm;
    QByteArray driver, card;
    bool operator==(const Identity &) const = default;
};

int resolve(const QByteArray &base, const QByteArray &driverPath, Identity &identity)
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
    if (!identity.driver.endsWith("/amdgpu") && identity.driver != "amdgpu")
        return ENODEV;
    const auto drm = base + "/drm/";
    if (::access(drm.constData(), R_OK | X_OK) < 0)
        return errno;
    for (const auto &entry : QDir(QFile::decodeName(drm)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto name = QFile::encodeName(entry);
        if (numbered(name, "card")) {
            identity.card = drm + name;
            return identify(identity.card, identity.drm);
        }
    }
    return ENODEV;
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

    void live(Batch &batch, GpuSnapshot &out)
    {
        out.dedicatedTotal = capacity;
        out.dedicatedUsed = vram.scalar(batch);
        out.sharedUsed = shared.scalar(batch);
        out.usagePercent = usage.scalar(batch, 100);
        if (!binary) {
            out.videoPercent = video.scalar(batch, 100);
            if (video.absent && versionError.reason != GpuError::None)
                out.videoPercent = {State::Failed, 0, {}, versionError};
        }
        hw->live(batch, out, !metricsError);
        if (metricsError && metricsError != ENOENT) {
            out.powerUw = {State::Failed, 0, {}, {metricsError == EACCES ? GpuError::Denied : GpuError::Open, metricsError}};
            if (video.absent)
                out.videoPercent = out.powerUw;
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
        control.absent = false;
        if (text(control, policy, data, result) == "on" || sensors.connected(policy))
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

struct Device {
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
            Node pci, drm;
            char target[4096];
            const auto n = ::readlink(driverPath.constData(), target, sizeof(target));
            if (n > 0 && n < ssize_t(sizeof(target)) && QByteArrayView(target, n) == id.driver
                && !identify(base, pci) && pci == id.pci && !identify(id.card, drm) && drm == id.drm) {
                check = false;
                checkHwmon = true;
                return true;
            }
        }
        Identity current;
        const int error = resolve(base, driverPath, current);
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

    void sample(GpuSnapshot &out, GpuFiles &io, const CpuCollector::Clock &clock,
                bool entering, std::stop_token stop)
    {
        const auto start = out.time.monotonic;
        const bool amd = out.driver == u"amdgpu";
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
        if (amd && (check || previous != runtime || sleeping(runtime) || runtime == Runtime::Missing || runtime == Runtime::Error)) {
            if (!verify(out, runtime, io))
                return;
        } else if (!amd && runtime == Runtime::Missing) {
            Node node;
            if (const auto error = identify(base, node)) {
                out.state = error == ENOENT ? GpuState::Gone : GpuState::Unavailable;
                out.failure = {GpuError::Identity, error};
                return;
            }
        }
        if (stop.stop_requested())
            return;
        previous = runtime;
        if (sleeping(runtime) || runtime == Runtime::Error) {
            inactive(out, runtime);
            return;
        }
        out.state = GpuState::Active;
        if (!amd)
            return;
        if (runtime == Runtime::Active && quiet.waiting(start, entering)) {
            out.state = GpuState::Quiet;
            keep(out, last);
            return;
        }
        if (runtime != Runtime::Active) {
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
        if (checkHwmon && s.hw) {
            Node current;
            if (s.hw->dir.isEmpty() || identify(s.hw->dir, current) || s.hw->node != current) {
                s.hw.reset();
                due = true;
            } else {
                // Retry denied or malformed limits on the same hwmon too.
                s.hw->edge.deferred = s.hw->junction.deferred = s.hw->memory.deferred = false;
            }
        }
        checkHwmon = false;
        const bool missingHwmon = !s.hw || s.hw->dir.isEmpty();
        s.prepare(base, batch);
        due |= missingHwmon && !s.hw->dir.isEmpty();
        if (!stop.stop_requested() && s.binary)
            out.videoPercent = s.metrics.video(batch);
        if (!stop.stop_requested())
            s.live(batch, out);
        if (!stop.stop_requested()) {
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

const GpuSnapshot *GpuCollector::sample(qsizetype index, bool entering, std::stop_token stop)
{
    if (stop.stop_requested() || index < 0 || index >= d->cards.size())
        return nullptr;
    const auto &card = d->cards.at(index);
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
        device->sample(next, *d->files, d->clock, entering, stop);
        if (stop.stop_requested())
            return nullptr;
        next.generation = device->generation;
        device->lastTime = next.time;
    }
    d->published = std::move(next);
    return &d->published;
}
}
