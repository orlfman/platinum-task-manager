// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpuclients_p.h"
#include "data/samplefile_p.h"

#include <algorithm>
#include <climits>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

namespace About
{
int GpuFiles::openInfo(int process, const char *relative)
{
    const int fd = ::openat(process, relative, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    return fd < 0 ? -errno : fd;
}

int GpuFiles::readLink(int directory, const char *name, char *data, size_t size)
{
    const auto n = ::readlinkat(directory, name, data, size);
    return n < 0 ? -errno : int(n);
}

namespace Detail
{
namespace
{
using State = GpuValueState;
using Number = std::optional<quint64>;
enum Engine { Render, Compute, Video, Count };

struct Counter {
    Number busy, total;
    int capacity = 1;
    bool reported = false;
};

struct Client {
    quint64 id = 0;
    std::array<Counter, Count> engines;
    Number memory;
};

struct Owner {
    ino_t process;
    int fd;
    quint64 id;
};

Number bytes(QByteArrayView value)
{
    // DRM defaults to bytes, even for unitless zero.
    quint64 scale = 1;
    const auto split = value.indexOf(' ');
    if (split >= 0) {
        const auto unit = value.sliced(split).trimmed();
        if (unit == "KiB") scale = 1024;
        else if (unit == "MiB") scale = 1024 * 1024;
        else if (unit != "B") return {};
        value = value.first(split);
    }
    const auto n = number<quint64>(value);
    if (!n || *n > UINT64_MAX / scale)
        return {};
    return *n * scale;
}

Number sum(Number a, Number b)
{
    if (!a || !b || *a > UINT64_MAX - *b)
        return {};
    return *a + *b;
}

enum class Result { Valid, Other, Invalid };

Result parse(QByteArrayView data, QByteArrayView address, bool xe, Client &client)
{
    if (!data.endsWith('\n') || data.contains('\0'))
        return Result::Invalid;
    QByteArrayView driver, pci;
    Number id, system, gtt;
    bool hasSystem = false, hasGtt = false;
    std::array<bool, Count> capacitySeen{}, totalSeen{};
    constexpr std::array i915Names{"render", "compute", "video"};
    constexpr std::array xeNames{"rcs", "ccs", "vcs"};
    const auto &names = xe ? xeNames : i915Names;
    while (!data.empty()) {
        const auto end = data.indexOf('\n');
        const auto line = data.first(end);
        data = data.sliced(end + 1);
        const auto colon = line.indexOf(':');
        if (colon < 0 || !line.startsWith("drm-"))
            continue;
        const auto key = line.first(colon);
        const auto value = line.sliced(colon + 1).trimmed();
        if (key == "drm-driver") {
            if (!driver.isNull()) return Result::Invalid;
            driver = value;
        } else if (key == "drm-pdev") {
            if (!pci.isNull()) return Result::Invalid;
            pci = value;
        } else if (key == "drm-client-id") {
            if (id || !(id = number<quint64>(value))) return Result::Invalid;
        } else if (key == (xe ? "drm-total-system" : "drm-total-system0")) {
            system = hasSystem ? Number{} : bytes(value);
            hasSystem = true;
        } else if (xe && key == "drm-total-gtt") {
            gtt = hasGtt ? Number{} : bytes(value);
            hasGtt = true;
        } else {
            const auto dash = key.lastIndexOf('-');
            const auto suffix = key.sliced(dash + 1);
            const auto prefix = key.first(dash);
            for (int i = 0; i < Count; ++i) {
                if (suffix != names[i])
                    continue;
                auto &engine = client.engines[i];
                if (prefix == (xe ? "drm-cycles" : "drm-engine")) {
                    if (!engine.reported && (xe || value.endsWith(" ns")))
                        engine.busy = number<quint64>(xe ? value : value.chopped(3));
                    else
                        engine.busy.reset();
                    engine.reported = true;
                } else if (xe && prefix == "drm-total-cycles") {
                    engine.total = totalSeen[i] ? Number{} : number<quint64>(value);
                    totalSeen[i] = true;
                } else if (prefix == "drm-engine-capacity") {
                    const auto cap = number<unsigned>(value).value_or(0);
                    engine.capacity = !capacitySeen[i] && cap <= 1024 ? int(cap) : 0;
                    capacitySeen[i] = true;
                }
            }
        }
    }
    if ((!driver.empty() && driver != (xe ? "xe" : "i915")) || (!pci.empty() && pci != address))
        return Result::Other;
    if (driver.empty() || pci.empty() || !id || !*id)
        return Result::Invalid;
    client.id = *id;
    client.memory = xe ? sum(system, gtt) : system;
    return Result::Valid;
}

// getdents64 reuses stack buffers instead of allocating a DIR per process.
template<class Visit>
int entries(int dir, std::stop_token stop, Visit visit)
{
    alignas(dirent64) char buffer[16384];
    while (!stop.stop_requested()) {
        const auto n = ::getdents64(dir, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return n ? errno : 0;
        for (int offset = 0; offset < n;) {
            const auto *item = reinterpret_cast<const dirent64 *>(buffer + offset);
            if (stop.stop_requested())
                return ECANCELED;
            if (item->d_name[0] >= '0' && item->d_name[0] <= '9') {
                if (const int error = visit(*item))
                    return error;
            }
            offset += item->d_reclen;
        }
    }
    return ECANCELED;
}

bool candidate(QByteArrayView target)
{
    const auto name = target.sliced(target.lastIndexOf('/') + 1);
    const auto prefix = name.startsWith("card") ? 4 : name.startsWith("renderD") ? 7 : 0;
    return prefix && name.size() > prefix && std::ranges::all_of(name.sliced(prefix),
        [](char c) { return c >= '0' && c <= '9'; });
}

bool vanished(int error)
{
    return error == ENOENT || error == ESRCH;
}
}

struct GpuClients::Data {
    QByteArray proc, address;
    bool xe;
    quint64 highest = 0;
    std::array<Number, Count> totals{};
    std::vector<Client> previous, current;
    std::vector<Owner> owners, nextOwners;
    std::vector<quint64> blocked;

    Data(QByteArray path, QByteArray pci, bool isXe)
        : proc(std::move(path)), address(std::move(pci)), xe(isXe) {}

    void lost(ino_t process, int fd = -1, bool malformed = false)
    {
        for (const auto &owner : owners) {
            if (owner.process == process && (fd < 0 || fd == owner.fd)) {
                blocked.push_back(owner.id);
                // Lost access costs one scan. A readable but corrupt record
                // still belongs to a visible descriptor and must fail closed.
                if (malformed)
                    nextOwners.push_back(owner);
            }
        }
    }
};

GpuClients::GpuClients(QByteArray proc, QByteArray address, bool xe)
    : d(std::make_unique<Data>(std::move(proc), std::move(address), xe)) {}

GpuClients::~GpuClients() = default;

void GpuClients::reset()
{
    intervalStart.reset();
    d->previous.clear();
    d->owners.clear();
    d->highest = 0;
    d->totals = {};
}

GpuFailure GpuClients::scan(GpuFiles &io, std::stop_token stop, const std::function<bool()> &beforeRead)
{
    auto &s = *d;
    s.current.clear();
    s.nextOwners.clear();
    s.blocked.clear();
    constexpr int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
    Fd root(::open(s.proc.constData(), flags));
    if (root.value < 0)
        return {errno == EACCES ? GpuError::Denied : GpuError::Open, errno};
    const int error = entries(root.value, stop, [&](const dirent64 &pid) {
        if (!number<uint>(pid.d_name).value_or(0))
            return 0;
        // Pin the process directory for both paths. Unlike a textual PID,
        // this cannot start referring to a replacement during the walk.
        Fd process(::openat(root.value, pid.d_name, flags));
        Fd files(process.value < 0 ? -1 : ::openat(process.value, "fd", flags));
        if (files.value < 0) {
            if (!vanished(errno))
                s.lost(pid.d_ino);
            return 0;
        }
        const int result = entries(files.value, stop, [&](const dirent64 &file) {
            const auto fd = number<unsigned>(file.d_name);
            if (!fd || *fd > INT_MAX)
                return 0;
            char target[4096];
            const int n = io.readLink(files.value, file.d_name, target, sizeof(target));
            if (n < 0 || n >= int(sizeof(target))) {
                if (!vanished(-n))
                    s.lost(pid.d_ino, *fd);
                return 0;
            }
            if (!candidate({target, n}))
                return 0;
            struct statx st{};
            if (::statx(files.value, file.d_name, AT_STATX_DONT_SYNC, STATX_TYPE, &st) < 0) {
                if (!vanished(errno))
                    s.lost(pid.d_ino, *fd);
                return 0;
            }
            if (!(st.stx_mask & STATX_TYPE) || !S_ISCHR(st.stx_mode))
                return 0;
            const auto device = makedev(st.stx_rdev_major, st.stx_rdev_minor);
            if (device != nodes[0] && device != nodes[1])
                return 0;
            if (stop.stop_requested())
                return ECANCELED;
            char path[32] = "fdinfo/";
            const auto size = strlen(file.d_name);
            if (size > 10)
                return 0;
            memcpy(path + 7, file.d_name, size + 1);
            const int handle = io.openInfo(process.value, path);
            if (handle < 0) {
                if (!vanished(-handle))
                    s.lost(pid.d_ino, *fd);
                return 0;
            }
            if (stop.stop_requested() || !beforeRead()) {
                io.close(handle);
                return ECANCELED;
            }
            char data[16384];
            const int length = io.read(handle, data, sizeof(data));
            io.close(handle);
            Client client;
            if (length < 0 && vanished(-length))
                return 0;
            const auto parsed = length > 0 && length < int(sizeof(data))
                ? parse({data, length}, s.address, s.xe, client) : Result::Invalid;
            if (parsed == Result::Invalid)
                s.lost(pid.d_ino, *fd, length > 0);
            if (parsed == Result::Valid) {
                s.current.push_back(client);
                s.nextOwners.push_back({pid.d_ino, int(*fd), client.id});
            }
            return 0;
        });
        return vanished(result) ? 0 : result;
    });
    return error ? GpuFailure{GpuError::Read, error} : GpuFailure{};
}

void GpuClients::commit(GpuSnapshot &out)
{
    auto &s = *d;
    auto &clients = s.current;
    std::ranges::sort(clients, {}, &Client::id);
    clients.erase(std::ranges::unique(clients, {}, &Client::id).begin(), clients.end());
    const bool incomplete = std::ranges::any_of(s.blocked, [&](quint64 id) {
        return !std::ranges::binary_search(clients, id, {}, &Client::id);
    });
    const auto at = out.time.boottime;
    const auto now = out.time.monotonic;
    const bool first = !intervalStart;
    const auto fresh = [at](quint64 v) { return GpuValue<>{State::Fresh, v, at, {}}; };

    Number memory = 0;
    std::array<Number, Count> totals{};
    std::array<int, Count> capacity{}, reports{};
    std::array<double, Count> rate{};
    std::array<bool, Count> bad{}, conflict{};
    // Render and compute contribute to one reading, video to another.
    struct Contributions {
        bool stalled = false, measured = false;
        bool available() const { return !stalled || measured; }
    } usage, video;
    for (auto &client : clients) {
        memory = sum(memory, client.memory);
        const auto it = std::ranges::lower_bound(s.previous, client.id, {}, &Client::id);
        const bool known = it != s.previous.end() && it->id == client.id;
        for (int i = 0; i < Count; ++i) {
            auto &counter = client.engines[i];
            if (!counter.reported)
                continue;
            ++reports[i];
            if (!s.xe)
                counter.total = now.count();
            if (!totals[i])
                totals[i] = counter.total;
            if (!capacity[i])
                capacity[i] = counter.capacity;
            conflict[i] |= !counter.capacity || capacity[i] != counter.capacity;
            if (conflict[i] || !counter.busy || !counter.total) {
                bad[i] = true;
                continue;
            }
            Counter old;
            if (known) {
                old = it->engines[i];
                if (!old.busy || !old.total || old.capacity != counter.capacity) {
                    bad[i] = true;
                    continue;
                }
            } else {
                if (first || client.id <= s.highest)
                    continue;
                old.busy = 0;
                old.total = s.xe ? s.totals[i] : Number(intervalStart->count());
                if (!old.total) {
                    bad[i] = true;
                    continue;
                }
            }
            // A sleeping tick advances the common i915 start only for
            // counters that did not stall on an earlier observation.
            if (!s.xe && old.total == s.totals[i])
                old.total = intervalStart->count();
            auto &group = i == Video ? video : usage;
            if (*counter.total <= *old.total || *counter.busy < *old.busy) {
                // Keep the paired baseline. Other clients can still supply
                // a delta, including a measured zero from an idle client.
                if (known)
                    counter = old;
                group.stalled = true;
                continue;
            }
            const double elapsed = *counter.total - *old.total;
            const double delta = *counter.busy - *old.busy;
            // htop-gpu's accounting tolerance, 25% plus 1 ms for host time.
            if (delta > elapsed * counter.capacity * 1.25 + (s.xe ? 0 : 1000000)) {
                if (known) {
                    counter.busy.reset();
                    bad[i] = true;
                }
                continue; // An older client could just have become readable.
            }
            group.measured = true;
            rate[i] += 100.0 * delta / elapsed;
        }
    }
    for (int i = 0; i < Count; ++i) {
        if (reports[i] && (size_t(reports[i]) != clients.size() || rate[i] > capacity[i] * 125. + 1))
            bad[i] = true;
    }
    if (reports[Render] || reports[Compute])
        unsupported = false;
    else if (!clients.empty() && !incomplete)
        unsupported = true;
    if (reports[Video])
        videoEngines = conflict[Video] ? 0 : capacity[Video];
    if (videoSource == VideoSource::Unknown && !clients.empty() && !incomplete && !unsupported)
        videoSource = reports[Video] ? VideoSource::Present : VideoSource::Absent;
    if (!incomplete) {
        if (memory)
            out.sharedUsed = fresh(*memory);
        if (clients.empty() || !first) {
            const auto percent = [&](double n) { return fresh(qRound64(std::min(100., n))); };
            if (!bad[Render] && !bad[Compute] && usage.available())
                out.usagePercent = percent(rate[Render] + rate[Compute]);
            if (clients.empty())
                out.videoPercent = fresh(0);
            else if (reports[Video] && !bad[Video] && videoEngines && video.available())
                out.videoPercent = percent(rate[Video] / videoEngines);
        }
    }
    if (!clients.empty())
        s.highest = std::max(s.highest, clients.back().id);
    s.previous = clients;
    s.owners = s.nextOwners;
    s.totals = totals;
    intervalStart = now;
}
}
}
