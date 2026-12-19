// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/systemdata.h"

#include <array>
#include <span>
#include <vector>

namespace About
{
enum class NetworkKind { Ethernet, Wifi };
enum class NetworkAddressKind { IPv4, IPv6UniqueLocal, IPv6LinkLocal };

struct NetworkAddress {
    QString text;
    NetworkAddressKind kind;
    bool deprecated;
    bool temporary;
};

struct NetworkAdapter {
    int ifindex = 0;
    quint64 registration = 0; // Identity of the sysfs node, stable across renames.
    NetworkKind kind = NetworkKind::Ethernet;
    int labelNumber = 0; // Zero when this is the only adapter of its kind.
    QString model, fullModel;
    bool connected = false;
    bool adminDown = true;
    bool runtimeSuspended = false;
    std::optional<int> speedMbps;
    QList<NetworkAddress> addresses;
};

struct NetworkInventory {
    QList<NetworkAdapter> adapters;
    std::optional<int> defaultIfindex;

private:
    friend class NetworkCollector;
    friend class NetworkWatcher;
    QList<int> ignoredIfindexes;
};

struct NetworkCounters {
    int ifindex = 0;
    quint64 registration = 0;
    quint64 receiveBytes = 0, transmitBytes = 0;
    std::chrono::nanoseconds sampledAt{};
};

enum class NetworkCounterChange { Continuous, Registration, Rollback };
NetworkCounterChange networkCounterChange(const NetworkCounters &previous, const NetworkCounters &current);

enum class WifiGeneration { Wifi4 = 4, Wifi5, Wifi6, Wifi6E, Wifi7 };
enum class WifiBand { GHz24, GHz5, GHz6, GHz60 };

struct WifiDetails {
    std::optional<int> signalDbm, widthMHz;
    int signalBars = 0; // Zero means unknown.
    std::optional<quint32> receiveKbps, transmitKbps;
    std::optional<WifiGeneration> generation;
    std::optional<WifiBand> band;
    std::optional<quint8> linkId;
    int linkCount = 0; // Zero means unknown.
    // Empty on a hidden network. The UI can translate the placeholder on demand.
    QStringView networkName() const & { return {m_name.data(), m_nameSize}; }
    QStringView networkName() const && = delete;

private:
    friend class NetworkCollector;
    std::array<char16_t, 32> m_name{};
    qsizetype m_nameSize = 0;
};

struct NetworkModel {
    QString vendor, model;
};

// The netlink seam carries datagrams from the kernel directly to the parser.
// Receive returns a byte count, or negative errno. Protocol is fixed per instance.
class NetworkTransport
{
public:
    virtual ~NetworkTransport() = default;
    virtual bool open(quint32 groups) = 0;
    virtual void close() = 0;
    virtual int descriptor() const = 0;
    virtual quint32 port() const = 0;
    virtual bool send(std::span<const std::byte> request) = 0;
    virtual int receive(std::vector<std::byte> &buffer, quint32 &sender, std::chrono::milliseconds timeout) = 0;
};

std::unique_ptr<NetworkTransport> networkKernelTransport(int protocol);

// Worker-owned. No handles are opened until the first read. Recreate after a
// stop if the page wants to release the sockets and clear the Wi-Fi history.
class NetworkCollector
{
public:
    using Clock = std::function<std::chrono::nanoseconds()>;
    using ReadModel = std::function<NetworkModel(const QString &sysfsPath)>;
    explicit NetworkCollector(const SystemPaths &paths = {}, std::unique_ptr<NetworkTransport> route = {},
                              std::unique_ptr<NetworkTransport> generic = {}, Clock clock = {}, ReadModel model = {});
    ~NetworkCollector();

    // A failed link dump leaves the previous inventory intact in the collector.
    std::optional<NetworkInventory> readInventory();
    // One output slot per index, in caller order. Unknown/skipped/failed reads
    // leave an empty slot. The caller can reuse its output storage each tick.
    void readCounters(std::span<const int> ifindexes, std::span<std::optional<NetworkCounters>> output);
    std::optional<NetworkCounters> readCounters(int ifindex);
    // Call only for the selected adapter. Changing selection clears the Wi-Fi baseline.
    std::optional<WifiDetails> readWifi(int ifindex);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

// A separate nonblocking socket. The future page supplies its latest
// inventory to drain(), then schedules a worker resync if it returns true.
class NetworkWatcher
{
public:
    explicit NetworkWatcher(std::unique_ptr<NetworkTransport> route = {});
    ~NetworkWatcher();
    bool open();
    void close();
    int descriptor() const;
    bool drain(const NetworkInventory &inventory);

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
