// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskscanner.h"
#include "diskpools.h"

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <pthread.h>
#include <set>
#include <system_error>
#include <thread>
#include <time.h>

namespace About
{
using namespace std::chrono;

struct DiskScanner::Shared {
    std::mutex mutex;
    std::condition_variable wake;
    std::condition_variable changed; // For pause(), or every change would wake an idle thread.
    bool wanted = false, closed = false;
    quint64 stops = 0; // How often scanning was stopped.
    std::optional<DiskLook> next;
    quint64 visit = 0; // Zero: nobody is looking.
    quint64 mounts = 0, list = 0;
    Publish publish;
    Found found;
    SystemPaths paths;
    DiskSources sources;
    // Used by the scan thread only.
    quint64 lookVisit = 0, lookMounts = 0; // Those of the look under way.
    quint64 scanStops = 0; // As it was when the scan under way began.
    std::optional<DiskInventory> published;
    std::optional<DiskFindings> findings;
    DiskPools pools;

    static qint64 now()
    {
        timespec time{};
        ::clock_gettime(CLOCK_BOOTTIME, &time);
        return qint64(time.tv_sec) * 1000 + time.tv_nsec / 1000000;
    }

    bool scanStopped()
    {
        const std::scoped_lock lock(mutex);
        return closed || stops != scanStops;
    }

    // Whether anybody still wants what this look finds.
    bool current(const DiskLook &look)
    {
        const std::scoped_lock lock(mutex);
        return !closed && !next && visit == look.visit && mounts == look.mounts; // A new list always brings a look.
    }

    // In the middle of a look. Ends at once when current() does.
    void pause(milliseconds time)
    {
        std::unique_lock lock(mutex);
        changed.wait_for(lock, time, [&] { return closed || next || visit != lookVisit || mounts != lookMounts; });
    }

    // The same for a temperature. It belongs to the drive, so a change of
    // mounts or a newer look at the same drive leaves it alone.
    bool measuring(const DiskLook &look, const Disk &disk)
    {
        const std::scoped_lock lock(mutex);
        if (closed || visit != look.visit)
            return false;
        if (!next)
            return true;
        const auto now = std::ranges::find(next->inventory.disks, disk.id, &Disk::id);
        return next->temperature && next->shown == look.shown && now != next->inventory.disks.end()
            && now->type == disk.type && now->available == disk.available;
    }

    void deliver(const DiskInventory &inventory)
    {
        if (published == inventory)
            return;
        const std::scoped_lock lock(mutex);
        if (closed || stops != scanStops)
            return; // Another scan may be waiting by now, but not this one.
        published = inventory;
        publish(inventory);
    }

    void deliver(const DiskFindings &result)
    {
        if (findings == result)
            return;
        const std::scoped_lock lock(mutex);
        if (closed || visit != result.visit || mounts != result.mounts || list != result.list || !found)
            return;
        findings = result;
        found(result);
    }
};

// Keeps what it found between looks, for as long as it may be shown.
class DiskScanner::Looker
{
public:
    explicit Looker(Shared &shared) : m_shared(shared) {}

    // Everything here can take minutes, checks included. So whether anybody
    // still wants the answer is the last question before each request, and
    // the last one before its answer is kept.
    // True: the mount list was out of date.
    bool look(const DiskLook &look)
    {
        m_look = look;
        m_shared.lookVisit = look.visit;
        m_shared.lookMounts = look.mounts;
        const auto started = now();
        DiskMountWatch watch;
        const auto mounts = readDiskMounts(m_shared.paths, &watch);
        if (m_sensor != sensor())
            m_temperature.reset();
        m_filesystems.reset();
        const auto find = [&] {
            if (mounts) {
                m_filesystems = diskFilesystems(*mounts, look.inventory, m_shared.paths, m_shared.sources, &m_unplaced);
                forgetOld(watch);
            }
            report();
        };
        // The names are known without asking a disk, except those of ZFS, which
        // only its own tool can tell. One that was known a moment ago is worth
        // the wait, or its row would come and go with every mount.
        auto &pools = m_shared.pools;
        QList<QByteArray> names;
        for (const auto &mount : mounts.value_or(QList<DiskMount>())) {
            if (const auto pool = diskPoolName(mount); !pool.isEmpty() && !names.contains(pool))
                names << pool;
        }
        if (names.size() > 1)
            std::ranges::stable_sort(names, {}, [&](const QByteArray &pool) { return pools.asked(pool); });
        pools.check(mounts.value_or(QList<DiskMount>()), look.inventory, m_shared.paths);
        const bool wait = std::ranges::any_of(names, [&](const QByteArray &pool) { return pools.outdated(pool); });
        if (!wait)
            find();
        bool changed = wait;
        for (const auto &pool : names) {
            if (!m_shared.current(look))
                return false;
            const auto time = now();
            changed |= pools.update(pool, m_shared.sources, time);
            if (now() - time >= SlowMs)
                break; // The others next time, or nothing else gets its turn.
        }
        if (!names.empty() && watch.changed())
            return true; // The answers may be about pools that this list doesn't have.
        if (changed)
            find();

        bool outdated = false;
        // What the kernel answers comes first. Then other programs, those that
        // took long the last time at the end, and each group by turns, because
        // a new look comes every ten seconds and starts all over.
        // Read through the constant one: otherwise the list is copied.
        auto sorted = m_filesystems.value_or(QList<DiskFilesystem>());
        const auto &filesystems = std::as_const(sorted);
        std::erase_if(m_turns, [&](const auto &entry) {
            return std::ranges::none_of(filesystems, [&](const DiskFilesystem &f) { return f.mount.id == entry.first; });
        });
        const auto program = [](const DiskFilesystem &f) { return !f.pool.isEmpty() || f.mount.type == "fuseblk"; };
        const auto turn = [&](const DiskFilesystem &f) { const auto entry = m_turns.find(f.mount.id); return entry == m_turns.end() ? Turn() : entry->second; };
        const auto eligible = [&](const DiskFilesystem &f) {
            const auto rule = diskSpaceRule(f, look.inventory);
            return rule != DiskSpaceRule::Never && std::ranges::any_of(f.disks, [&](const DiskId &id) { return look.shown.contains(id); })
                && (rule == DiskSpaceRule::Always || known(f) != m_known.end() || justActive(f));
        };
        std::optional<int> overdue; // The one slow mount that goes before the other programs.
        QList<int> asleep; // Those that were tried for it and weren't ready.
        if (!m_turns.empty() || std::ranges::any_of(filesystems, program)) {
            // The oldest that can be asked now. One on a disk that isn't shown
            // or sleeps would keep the turn for good.
            std::vector<const DiskFilesystem *> waiting;
            for (const auto &filesystem : filesystems) {
                const auto last = turn(filesystem);
                if (last.slow && started - last.askedMs >= OverdueMs && eligible(filesystem))
                    waiting.push_back(&filesystem);
            }
            std::ranges::stable_sort(waiting, {}, [&](const DiskFilesystem *f) { return turn(*f).askedMs; });
            for (const auto *filesystem : waiting) {
                if (disksReady(*filesystem, look.inventory, m_shared.paths)) {
                    overdue = filesystem->mount.id;
                    break;
                }
                asleep << filesystem->mount.id;
            }
            std::ranges::stable_sort(sorted, {}, [&](const DiskFilesystem &f) {
                const auto last = turn(f);
                const int group = f.mount.id == overdue ? 1 : last.slow ? 3 : program(f) ? 2 : 0;
                return std::make_pair(group, last.askedMs);
            });
        }
        for (const auto &filesystem : filesystems) {
            const auto wanted = [&] { return m_shared.current(look); };
            const auto rule = diskSpaceRule(filesystem, look.inventory);
            if (rule == DiskSpaceRule::Never
                || std::ranges::none_of(filesystem.disks, [&](const DiskId &id) { return look.shown.contains(id); }))
                continue;
            auto counted = known(filesystem);
            const bool maybe = rule == DiskSpaceRule::Always || counted != m_known.end() || justActive(filesystem);
            if (!maybe || asleep.contains(filesystem.mount.id) || (filesystem.mount.id != overdue && turn(filesystem).slow && now() - started >= SlowBudgetMs)
                // The overdue one was checked to be chosen, and all are again
                // right before they're asked. So nobody pays for the choice.
                || (filesystem.mount.id != overdue && !disksReady(filesystem, look.inventory, m_shared.paths)))
                continue;
            if (!wanted())
                return false;
            quint64 opened = 0;
            const auto may = [&](quint64 identity) {
                opened = identity;
                // vfat counts its clusters once per mount, so only that very
                // mount is spared the question.
                const bool answered = identity && counted != m_known.end() && counted->identity == identity;
                return disksReady(filesystem, look.inventory, m_shared.paths)
                    && (rule == DiskSpaceRule::Always || answered || justActive(filesystem)) && wanted();
            };
            const auto time = now(); // It may be older than its arrival, never younger.
            const auto answer = ask(filesystem, watch, may);
            if (const bool slow = now() - time >= SlowMs; slow || program(filesystem))
                m_turns[filesystem.mount.id] = {time, slow};
            else if (!m_turns.empty())
                m_turns.erase(filesystem.mount.id);
            const bool same = std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
                return diskPresent(*std::ranges::find(look.inventory.disks, id, &Disk::id), m_shared.paths);
            });
            if (!wanted())
                return false;
            // Another mount than the value is from: it goes, answer or not.
            const bool other = answer.replaced || (counted != m_known.end() && opened && opened != counted->identity);
            if (other && counted != m_known.end()) {
                m_known.erase(counted);
                counted = m_known.end();
                report();
            }
            if (answer.replaced) {
                outdated = true;
                continue;
            }
            if (!answer.space || !same)
                continue; // The last value stays until it's too old.
            if (counted != m_known.end())
                m_known.erase(counted);
            m_known.push_back({filesystem.mount, filesystem.disks, answer.identity, look.visit, look.mounts, *answer.space, time});
            report();
        }
        measure();
        return outdated;
    }

    // Reads the temperature when it's due: ten seconds after the last request,
    // whatever else brings a look in between.
    void measure()
    {
        m_dueMs.reset();
        const auto *disk = measured();
        if (!disk)
            return;
        if (const auto wanted = sensor(); m_sensor != wanted) {
            if (m_sensor.visit != wanted.visit || m_sensor.disk != wanted.disk)
                m_measuredMs.reset();
            m_sensor = wanted;
            m_hasSensor = m_thermometer.open(*disk, m_shared.paths);
        }
        if (!m_hasSensor || m_thermometer.finished())
            return;
        if (m_measuredMs && now() - *m_measuredMs < TemperaturePauseMs) {
            m_dueMs = *m_measuredMs + TemperaturePauseMs;
            return;
        }
        const auto ready = [&] {
            const bool fine = diskPresent(*disk, m_shared.paths) && diskAwake(*disk, m_shared.paths);
            return m_shared.measuring(m_look, *disk) && fine;
        };
        const bool usable = ready();
        if (!m_shared.measuring(m_look, *disk))
            return; // The next look decides.
        const auto time = now();
        m_measuredMs = time;
        m_dueMs = time + TemperaturePauseMs;
        if (!usable)
            return; // Asleep. Looked at again as often as it would be read.
        const auto celsius = m_thermometer.readCelsius();
        if (m_thermometer.finished())
            m_dueMs.reset();
        const auto keep = [&] {
            m_temperature = DiskTemperature{*celsius, m_thermometer.warning(), m_thermometer.critical(), time};
            m_temperature->normalize();
            report();
        };
        if (!celsius || !ready())
            return;
        keep();
        // Later, so a limit that hangs doesn't hold back the temperature.
        while (m_thermometer.needsLimit()) {
            if (!ready())
                return;
            const auto limit = m_thermometer.readNextLimit();
            if (!ready())
                return;
            m_thermometer.keep(limit); // Decides whether a failed one is tried again.
            keep();
        }
    }

    // When measure() wants to be called without a new look.
    std::optional<steady_clock::time_point> due() const
    {
        return m_dueMs ? std::optional(steady_clock::now() + milliseconds(std::max<qint64>(*m_dueMs - now() + 1, 0))) : std::nullopt;
    }

private:
    static constexpr qint64 TemperaturePauseMs = 10000;
    static constexpr qint64 SlowMs = 1000, SlowBudgetMs = 5000; // With three more seconds still below ten.
    static constexpr qint64 OverdueMs = 20000; // Two looks.

    // Of a mount that another program answers for, or that took long.
    struct Turn {
        qint64 askedMs = 0;
        bool slow = false;
    };

    // How full a mount was, and that it has answered before.
    struct Known {
        DiskMount mount;
        QList<DiskId> disks;
        quint64 identity = 0; // 0: this kernel can't tell.
        quint64 visit = 0, mounts = 0; // Those it was last checked for.
        DiskSpace space;
        qint64 timeMs = 0;
    };

    struct Sensor {
        quint64 visit = 0;
        DiskId disk;
        DiskType type = DiskType::Unknown; // Known a little after the disk itself.
        bool available = false;
        bool operator==(const Sensor &) const = default;
    };

    std::vector<Known>::iterator known(const DiskFilesystem &filesystem)
    {
        return std::ranges::find_if(m_known, [&](const Known &entry) {
            return entry.mount == filesystem.mount && entry.disks == filesystem.disks;
        });
    }

    // A value lives only as long as its filesystem may be asked. After a change
    // of mounts, or a time when nobody watched for one, it also has to be the
    // same mount still. Numbers, names and even devices are used again.
    void forgetOld(DiskMountWatch &watch)
    {
        std::erase_if(m_known, [&](Known &entry) {
            const auto filesystem = std::ranges::find_if(*m_filesystems, [&](const DiskFilesystem &f) {
                return entry.mount == f.mount && entry.disks == f.disks;
            });
            if (filesystem == m_filesystems->end() || diskSpaceRule(*filesystem, m_look.inventory) == DiskSpaceRule::Never)
                return true;
            if (entry.visit == m_look.visit && entry.mounts == m_look.mounts)
                return false;
            entry.visit = m_look.visit;
            entry.mounts = m_look.mounts;
            return !entry.identity || identity(*filesystem, watch) != entry.identity;
        });
    }

    quint64 identity(const DiskFilesystem &filesystem, DiskMountWatch &watch) const
    {
        const auto &sources = m_shared.sources;
        if (!sources.space)
            return diskMountIdentity(filesystem, watch);
        return sources.mountIdentity ? sources.mountIdentity(filesystem.mount.path) : 0;
    }

    template <typename May>
    DiskSpaceAnswer ask(const DiskFilesystem &filesystem, DiskMountWatch &watch, May may) const
    {
        const auto &sources = m_shared.sources;
        if (!sources.space)
            return readDiskSpace(filesystem, watch, may, sources);
        const auto unique = identity(filesystem, watch);
        return may(unique) ? DiskSpaceAnswer{sources.space(filesystem.mount.path), false, unique} : DiskSpaceAnswer{};
    }

    // Did every disk under it that has a motor finish something in the last ten
    // seconds? One for ZFS's cache or log can idle while the others work.
    bool justActive(const DiskFilesystem &filesystem) const
    {
        constexpr qint64 AwakeMs = 10000;
        const auto time = now();
        return std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
            if (diskSolid(*std::ranges::find(m_look.inventory.disks, id, &Disk::id)))
                return true;
            const auto finished = m_look.finished.find(id);
            return finished != m_look.finished.end() && time - finished->second <= AwakeMs;
        });
    }

    // The disk whose temperature is on the page.
    const Disk *measured() const
    {
        const auto &disks = m_look.inventory.disks;
        const auto disk = std::ranges::find(disks, m_look.shown.value(0), &Disk::id);
        return m_look.temperature && m_look.shown.size() == 1 && disk != disks.end() ? &*disk : nullptr;
    }

    Sensor sensor() const
    {
        const auto *disk = measured();
        return disk ? Sensor{m_look.visit, disk->id, disk->type, disk->available} : Sensor{};
    }

    static qint64 now() { return Shared::now(); }

    void report()
    {
        DiskFindings result{m_look.visit, m_look.mounts, m_look.list, {}};
        const auto fresh = [time = now()](qint64 since) { return time - since <= DiskStore::DetailsLifetimeMs; };
        for (const auto &disk : m_look.inventory.disks) {
            auto &details = result.details[disk.id];
            if (m_temperature && m_sensor.disk == disk.id && fresh(m_temperature->timeMs))
                details.temperature = m_temperature;
            if (!m_filesystems)
                continue; // Unknown, which isn't "not mounted".
            details.volumes.emplace();
            details.unplaced = m_unplaced;
            const DiskFilesystem *main = nullptr;
            for (const auto &filesystem : std::as_const(*m_filesystems)) {
                if (!filesystem.disks.contains(disk.id))
                    continue;
                const auto name = diskMountName(filesystem.mount.path);
                DiskVolume volume{name.shown, name.path, QString::fromUtf8(filesystem.mount.type), filesystem.disks,
                                  filesystem.moreDisks || !filesystem.complete, {}, 0};
                if (const auto entry = known(filesystem); entry != m_known.end() && fresh(entry->timeMs)) {
                    volume.space = entry->space;
                    volume.spaceTimeMs = entry->timeMs;
                }
                details.volumes->append(volume);
                // drivehealth 8858ebc, find_drives(): /, then /home, then the
                // biggest partition. The list is sorted that way up to there.
                const auto &path = filesystem.mount.path;
                const bool fixed = main && (main->mount.path == "/" || main->mount.path == "/home");
                if (!main || (!fixed && path != "/" && path != "/home" && filesystem.deviceBytes > main->deviceBytes))
                    main = &filesystem;
            }
            if (main)
                details.mainMount = diskMountName(main->mount.path).shown;
        }
        m_shared.deliver(result);
    }

    Shared &m_shared;
    DiskLook m_look; // The last one, for a temperature that's due without a new one.
    std::optional<QList<DiskFilesystem>> m_filesystems;
    bool m_unplaced = false;
    std::vector<Known> m_known;
    std::map<int, Turn> m_turns; // By mount.
    DiskThermometer m_thermometer;
    std::optional<DiskTemperature> m_temperature;
    Sensor m_sensor;
    std::optional<qint64> m_measuredMs, m_dueMs;
    bool m_hasSensor = false;
};

DiskScanner::DiskScanner(Publish publish, const SystemPaths &paths, DiskSources sources)
    : m_shared(std::make_shared<Shared>())
{
    m_shared->publish = std::move(publish);
    m_shared->paths = paths;
    m_shared->sources = std::move(sources);
    if (!m_shared->sources.pool)
        m_shared->sources.pool = [shared = m_shared.get()](const QByteArray &name) { return shared->pools.known(name); };
    m_shared->sources.pause = [shared = m_shared.get()](milliseconds time) { shared->pause(time); };
    m_shared->sources.stopped = [shared = m_shared.get()] { return shared->scanStopped(); };
}

DiskScanner::~DiskScanner()
{
    const std::scoped_lock lock(m_shared->mutex);
    m_shared->closed = true;
    m_shared->wake.notify_one();
    m_shared->changed.notify_one();
}

void DiskScanner::setFound(Found found)
{
    const std::scoped_lock lock(m_shared->mutex);
    m_shared->found = std::move(found);
}

void DiskScanner::scan()
{
    {
        const std::scoped_lock lock(m_shared->mutex);
        m_shared->wanted = true;
        m_shared->wake.notify_one();
    }
    start();
}

void DiskScanner::stopScanning()
{
    const std::scoped_lock lock(m_shared->mutex);
    m_shared->wanted = false;
    ++m_shared->stops;
    m_shared->wake.notify_one(); // It may be waiting to try again.
}

void DiskScanner::look(const DiskLook &look)
{
    {
        const std::scoped_lock lock(m_shared->mutex);
        m_shared->visit = look.visit;
        m_shared->mounts = look.mounts;
        m_shared->list = look.list;
        m_shared->next = look;
        m_shared->wake.notify_one();
        m_shared->changed.notify_one();
    }
    start();
}

void DiskScanner::stopLooking()
{
    const std::scoped_lock lock(m_shared->mutex);
    m_shared->visit = 0;
    m_shared->next.reset();
    m_shared->changed.notify_one();
}

void DiskScanner::mountsChanged(quint64 mounts)
{
    const std::scoped_lock lock(m_shared->mutex);
    m_shared->mounts = mounts;
    m_shared->changed.notify_one();
}

void DiskScanner::start()
{
    if (m_started)
        return;
    // The thread owns what it uses. Detached, because a disk that doesn't
    // answer would otherwise hold up the window.
    try {
        std::thread([shared = m_shared] {
            ::pthread_setname_np(::pthread_self(), "ptm-disks");
            run(shared);
        }).detach();
        m_started = true;
    } catch (const std::system_error &) {
        // No thread to be had. The next request tries again.
    }
}

void DiskScanner::scanOnce(Shared &shared, bool &complete)
{
    auto inventory = listDisks(shared.paths, shared.sources, shared.published ? &*shared.published : nullptr, &complete);
    if (!inventory) {
        complete = false;
        return;
    }
    // With / on ZFS only its tool knows the system disk, which decides what is
    // selected first. It's asked now, for three seconds at most.
    const auto mounts = readDiskMounts(shared.paths).value_or(QList<DiskMount>());
    const auto root = std::find_if(mounts.crbegin(), mounts.crend(), [](const DiskMount &m) { return m.path == "/"; });
    if (const auto pool = root == mounts.crend() ? QByteArray() : diskPoolName(*root); !pool.isEmpty()) {
        if (shared.scanStopped())
            return;
        shared.pools.check(mounts, *inventory, shared.paths);
        shared.pools.update(pool, shared.sources, Shared::now());
        inventory = listDisks(shared.paths, shared.sources, shared.published ? &*shared.published : nullptr, &complete);
        if (!inventory) {
            complete = false;
            return;
        }
    }
    // Show the list before anything that can wait for a disk, with what is known.
    shared.deliver(*inventory);
    for (qsizetype i = 0; i < inventory->disks.size(); ++i) {
        if (shared.scanStopped())
            return;
        // Published after each read, because the next one can hang. Not
        // changed in place: the receiver shares this list's memory by now.
        const auto update = [&](auto read) {
            auto disk = inventory->disks.at(i);
            read(disk, shared.paths, shared.sources);
            if (disk != inventory->disks.at(i)) {
                inventory->disks[i] = std::move(disk);
                shared.deliver(*inventory);
            }
        };
        update(readDiskCounting);
        update(readDiskType);
    }
}

void DiskScanner::run(const std::shared_ptr<Shared> &shared)
{
    constexpr int MaxRetries = 5; // After 1, 2, 4, 8 and 16 seconds.
    int retries = 0;
    std::optional<steady_clock::time_point> retryAt;
    Looker looker(*shared);
    for (;;) {
        bool scan = false;
        std::optional<DiskLook> look;
        {
            std::unique_lock lock(shared->mutex);
            const auto ready = [&] {
                return shared->wanted || shared->closed || shared->next || (retryAt && shared->stops != shared->scanStops);
            };
            auto until = looker.due();
            if (retryAt)
                until = until ? std::min(*until, *retryAt) : *retryAt;
            if (until)
                shared->wake.wait_until(lock, *until, ready);
            else
                shared->wake.wait(lock, ready);
            if (shared->closed)
                return;
            if (shared->stops != shared->scanStops)
                retryAt.reset();
            shared->scanStops = shared->stops;
            if (std::exchange(shared->wanted, false)) {
                scan = true;
                retries = 0;
            } else if (retryAt && steady_clock::now() >= *retryAt) {
                scan = true;
                ++retries;
            } else {
                look = std::exchange(shared->next, {});
            }
        }
        if (scan) {
            bool complete = true;
            scanOnce(*shared, complete);
            retryAt = complete || retries >= MaxRetries
                ? std::nullopt : std::optional(steady_clock::now() + seconds(1 << retries));
        } else if (look) {
            // Once more when the mount list turned out to be old.
            if (looker.look(*look))
                looker.look(*look);
        } else {
            looker.measure();
        }
    }
}
}
