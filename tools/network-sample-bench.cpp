// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "network/netdata.h"
#include "sample-bench_p.h"

#include <QCoreApplication>

#include <array>
#include <iostream>
#include <linux/genetlink.h>
#include <linux/nl80211.h>

using namespace About;

namespace
{
struct Timings {
    std::vector<double> cpu, wall;
    size_t allocs = 0;
    int failures = 0;

    void reserve(int count)
    {
        cpu.reserve(count);
        wall.reserve(count);
    }

    void measure(auto sample)
    {
        const auto wallStart = wallMicros();
        const auto cpuStart = cpuMicros();
        allocations = 0;
        countAllocations = true;
        const bool success = sample();
        countAllocations = false;
        const auto elapsedCpu = cpuMicros() - cpuStart;
        const auto elapsedWall = wallMicros() - wallStart;
        add(elapsedCpu, elapsedWall);
        allocs += allocations;
        failures += !success;
    }

    void add(double elapsedCpu, double elapsedWall)
    {
        cpu.push_back(elapsedCpu);
        wall.push_back(elapsedWall);
    }

    void print(const char *name)
    {
        if (cpu.empty()) {
            return;
        }
        std::cout << name << " n=" << cpu.size() << ": " << median(cpu) << " CPU us, "
                  << median(wall) << " wall us, failures=" << failures;
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << ", allocations=" << allocs;
#else
        std::cout << ", allocation count unavailable";
#endif
        std::cout << '\n';
    }
};

// Report the interface and station transaction costs independently. Read
// only the outgoing command and track receives by their byte counts.
class TimedGeneric final : public NetworkTransport
{
public:
    explicit TimedGeneric(int samples) : m_socket(networkKernelTransport(NETLINK_GENERIC))
    {
        interface.reserve(samples);
        station.reserve(samples);
    }

    Timings interface, station;

    bool open(quint32 groups) override { return m_socket->open(groups); }
    void close() override { m_socket->close(); }
    int descriptor() const override { return m_socket->descriptor(); }
    quint32 port() const override { return m_socket->port(); }

    bool send(std::span<const std::byte> request) override
    {
        if (m_active && m_received) {
            publish();
        }
        const auto command = std::to_integer<quint8>(request[NLMSG_HDRLEN]);
        m_active = command == NL80211_CMD_GET_INTERFACE ? &interface
            : command == NL80211_CMD_GET_STATION ? &station : nullptr;
        m_received = false;
        m_startWall = wallMicros();
        m_startCpu = cpuMicros();
        return m_socket->send(request);
    }

    int receive(std::vector<std::byte> &buffer, quint32 &sender, std::chrono::milliseconds timeout) override
    {
        const int result = m_socket->receive(buffer, sender, timeout);
        if (m_active) {
            m_cpu = cpuMicros() - m_startCpu;
            m_wall = wallMicros() - m_startWall;
            m_received = true;
            m_success = result > 0;
        }
        return result;
    }

    void publish()
    {
        if (m_active && m_received) {
            m_active->add(m_cpu, m_wall);
            m_active->failures += !m_success;
        }
        m_active = nullptr;
    }

private:
    std::unique_ptr<NetworkTransport> m_socket;
    Timings *m_active = nullptr;
    bool m_received = false, m_success = false;
    double m_cpu = 0, m_wall = 0, m_startCpu = 0, m_startWall = 0;
};

const char *kind(NetworkKind value)
{
    return value == NetworkKind::Ethernet ? "Ethernet" : "Wi-Fi";
}

const char *generation(std::optional<WifiGeneration> value)
{
    if (value) {
        switch (*value) {
        case WifiGeneration::Wifi4: return "4";
        case WifiGeneration::Wifi5: return "5";
        case WifiGeneration::Wifi6: return "6";
        case WifiGeneration::Wifi6E: return "6E";
        case WifiGeneration::Wifi7: return "7";
        }
    }
    return "unknown";
}

const char *band(std::optional<WifiBand> value)
{
    if (value) {
        switch (*value) {
        case WifiBand::GHz24: return "2.4 GHz";
        case WifiBand::GHz5: return "5 GHz";
        case WifiBand::GHz6: return "6 GHz";
        case WifiBand::GHz60: return "60 GHz";
        }
    }
    return "unknown";
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    const int samples = args.value(1, QStringLiteral("201")).toInt();
    if (samples < 2 || samples > 10000 || argc > 2) {
        std::cerr << "Usage: ptm-network-sample-bench [samples=201]\n";
        return 2;
    }

    auto generic = std::make_unique<TimedGeneric>(samples * 3);
    auto *const genericTimes = generic.get();
    NetworkCollector collector({}, {}, std::move(generic));
    std::optional<NetworkInventory> inventory;
    Timings cold, warm;
    cold.measure([&] { return (inventory = collector.readInventory()).has_value(); });
    cold.print("inventory cold");
    if (!inventory) {
        return 1;
    }
    for (int i = 1; i < samples; ++i) {
        warm.measure([&] { return collector.readInventory().has_value(); });
    }
    warm.print("inventory warm");

    std::optional<int> wifi;
    std::array<int, 2> kindCounts{};
    for (const auto &adapter : inventory->adapters) {
        ++kindCounts[adapter.kind == NetworkKind::Wifi];
        std::array<int, 3> addresses{};
        for (const auto &address : adapter.addresses) {
            ++addresses[size_t(address.kind)];
        }
        std::cout << kind(adapter.kind) << ' ' << std::max(1, adapter.labelNumber)
                  << ": connected=" << int(adapter.connected)
                  << ", default=" << int(inventory->defaultIfindex == adapter.ifindex)
                  << ", IPv4=" << addresses[0] << ", IPv6 ULA=" << addresses[1] << ", IPv6 link-local=" << addresses[2] << '\n';
        const auto initial = collector.readCounters(adapter.ifindex);
        if (initial) {
            Timings counters;
            for (int i = 0; i < samples; ++i) {
                counters.measure([&] { return collector.readCounters(adapter.ifindex).has_value(); });
            }
            counters.print("counter");
        } else {
            std::cout << "counter unavailable\n";
        }
        if (!wifi && adapter.kind == NetworkKind::Wifi && adapter.connected && !adapter.runtimeSuspended) {
            wifi = adapter.ifindex;
        }
    }
    std::cout << "adapters Ethernet=" << kindCounts[0] << ", Wi-Fi=" << kindCounts[1] << '\n';

    if (wifi) {
        const auto details = collector.readWifi(*wifi);
        genericTimes->publish();
        genericTimes->interface.cpu.clear();
        genericTimes->interface.wall.clear();
        genericTimes->station.cpu.clear();
        genericTimes->station.wall.clear();
        std::cout << "Wi-Fi details=" << int(details.has_value());
        if (details) {
            std::cout << ", generation=" << generation(details->generation) << ", band=" << band(details->band)
                      << ", links=" << details->linkCount;
        }
        std::cout << '\n';

        Timings wifiTick;
        for (int i = 0; i < samples; ++i) {
            wifiTick.measure([&] { return collector.readWifi(*wifi).has_value(); });
            genericTimes->publish();
        }
        wifiTick.print("Wi-Fi details");
        genericTimes->interface.print("Wi-Fi interface query");
        genericTimes->station.print("Wi-Fi station query");
    } else {
        std::cout << "Wi-Fi details=0\n";
    }

    NetworkWatcher watcher;
    Timings open, drain, close;
    int events = 0;
    for (int i = 0; i < samples; ++i) {
        open.measure([&] { return watcher.open(); });
        drain.measure([&] {
            events += watcher.drain(*inventory);
            return watcher.descriptor() >= 0;
        });
        close.measure([&] {
            watcher.close();
            return watcher.descriptor() < 0;
        });
    }
    open.print("watcher open");
    drain.print("watcher drain");
    close.print("watcher close");
    std::cout << "watcher relevant batches=" << events << '\n';
}
