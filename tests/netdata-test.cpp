// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "netdata.h"
#include "memorysize_p.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <arpa/inet.h>
#include <linux/genetlink.h>
#include <linux/if.h>
#include <linux/if_arp.h>
#include <linux/nl80211.h>
#include <linux/rtnetlink.h>

#include <algorithm>
#include <cstring>
#include <deque>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr quint32 Port = 333;
constexpr quint16 Family = 42;
constexpr quint16 StaDumpLinkStats = 367;
// RFC 7042 documentation identifier, marked local where used as an EUI-64.
constexpr unsigned char Hardware[] = {0x00, 0x00, 0x5e, 0x00, 0x53, 0x01};

template <typename T>
QByteArray bytes(const T &value)
{
    return {reinterpret_cast<const char *>(&value), sizeof(T)};
}

template <typename T>
T decode(QByteArrayView input)
{
    Q_ASSERT(input.size() >= qsizetype(sizeof(T)));
    T result{};
    std::memcpy(&result, input.data(), sizeof(T));
    return result;
}

QByteArray attr(quint16 type, const QByteArray &body)
{
    const nlattr header{quint16(sizeof(nlattr) + body.size()), type};
    QByteArray result = bytes(header) + body;
    result.resize(NLA_ALIGN(result.size()), '\0');
    return result;
}

template <typename T>
QByteArray attr(quint16 type, T value)
{
    return attr(type, bytes(value));
}

QByteArray nest(quint16 type, const QByteArray &body)
{
    return attr(type | NLA_F_NESTED, body);
}

struct Reply {
    quint16 type;
    QByteArray payload;
    quint16 flags = NLM_F_MULTI;
};

struct Frame {
    QByteArray data;
    quint32 sender = 0;
    int error = 0;
};

struct Sent {
    nlmsghdr header;
    QByteArray body;

    bool dump() const { return (header.nlmsg_flags & NLM_F_DUMP) != 0; }
    quint8 command() const { return decode<genlmsghdr>(body).cmd; }
    bool hasAttr(qsizetype offset, quint16 type) const
    {
        while (offset + qsizetype(sizeof(nlattr)) <= body.size()) {
            const auto attr = decode<nlattr>(QByteArrayView(body).sliced(offset));
            if (attr.nla_type == type) {
                return true;
            }
            if (attr.nla_len < sizeof(nlattr)) {
                break;
            }
            offset += NLA_ALIGN(attr.nla_len);
        }
        return false;
    }
};

QByteArray message(const Reply &reply, quint32 seq, quint32 port)
{
    const nlmsghdr header{quint32(sizeof(nlmsghdr) + reply.payload.size()), reply.type, reply.flags, seq, port};
    QByteArray aligned = bytes(header) + reply.payload;
    aligned.resize(NLMSG_ALIGN(aligned.size()), '\0');
    return aligned;
}

class FakeTransport final : public NetworkTransport
{
public:
    std::function<void(const Sent &)> respond;
    QList<Sent> sent;
    std::deque<Frame> frames;
    quint32 groups = 0;
    int openCount = 0, closeCount = 0;
    std::chrono::milliseconds wait{};
    bool active = false;

    bool open(quint32 subscribed) override
    {
        if (!active) {
            ++openCount;
        }
        groups = subscribed;
        active = true;
        return true;
    }

    void close() override
    {
        active = false;
        frames.clear();
        ++closeCount;
    }

    int descriptor() const override { return active ? 91 : -1; }
    quint32 port() const override { return Port; }

    bool send(std::span<const std::byte> request) override
    {
        const QByteArrayView view(reinterpret_cast<const char *>(request.data()), request.size());
        const auto header = decode<nlmsghdr>(view);
        const Sent item{header, view.sliced(NLMSG_HDRLEN).toByteArray()};
        sent.append(item);
        if (respond) {
            respond(item);
        }
        return true;
    }

    int receive(std::vector<std::byte> &buffer, quint32 &sender, std::chrono::milliseconds timeout) override
    {
        wait = timeout;
        if (frames.empty()) {
            return timeout == 0ms ? -EAGAIN : -ETIMEDOUT;
        }
        const auto frame = std::move(frames.front());
        frames.pop_front();
        if (frame.error) {
            return frame.error;
        }
        if (buffer.size() < size_t(frame.data.size())) {
            buffer.resize(frame.data.size());
        }
        std::memcpy(buffer.data(), frame.data.constData(), frame.data.size());
        sender = frame.sender;
        return int(frame.data.size());
    }

    void reply(const Sent &sent, const Reply &reply)
    {
        frames.push_back({message(reply, sent.header.nlmsg_seq, Port)});
    }

    void dump(const Sent &sent, const QList<Reply> &replies, quint16 flags = NLM_F_MULTI)
    {
        for (const auto &item : replies) {
            reply(sent, item);
        }
        reply(sent, {NLMSG_DONE, bytes(0), flags});
    }

    void event(const Reply &reply)
    {
        frames.push_back({message(reply, 0, 0)});
    }
};

Reply link(int index, unsigned flags = IFF_UP | IFF_RUNNING, quint16 type = ARPHRD_ETHER, QByteArray attrs = {})
{
    ifinfomsg msg{};
    msg.ifi_index = index;
    msg.ifi_flags = flags;
    msg.ifi_type = type;
    return {RTM_NEWLINK, bytes(msg) + attrs};
}

Reply counter(int index, quint64 rx, quint64 tx, QByteArray attrs = {})
{
    rtnl_link_stats64 stats{};
    stats.rx_bytes = rx;
    stats.tx_bytes = tx;
    auto reply = link(index, IFF_UP, ARPHRD_ETHER, attr(IFLA_STATS64, stats) + attrs);
    reply.flags = 0;
    return reply;
}

Reply route(int index, quint32 metric, int family = AF_INET, int table = RT_TABLE_MAIN,
            int type = RTN_UNICAST, int prefix = 0, quint32 flags = 0)
{
    rtmsg msg{};
    msg.rtm_family = family;
    msg.rtm_dst_len = prefix;
    msg.rtm_table = table <= 255 ? table : int(RT_TABLE_UNSPEC);
    msg.rtm_type = type;
    msg.rtm_flags = flags;
    return {RTM_NEWROUTE, bytes(msg) + attr(RTA_OIF, index) + attr(RTA_PRIORITY, metric) + attr(RTA_TABLE, quint32(table))};
}

QByteArray addressBytes(const char *value, int family)
{
    QByteArray buffer(family == AF_INET ? 4 : 16, '\0');
    if (::inet_pton(family, value, buffer.data()) != 1) {
        qFatal("Invalid synthetic address");
    }
    return buffer;
}

Reply addr(int index, const char *value, quint32 flags = 0, const char *local = nullptr)
{
    const int family = QByteArrayView(value).contains(':') ? AF_INET6 : AF_INET;
    ifaddrmsg msg{};
    msg.ifa_family = family;
    msg.ifa_index = index;
    QByteArray payload = bytes(msg) + attr(IFA_ADDRESS, addressBytes(value, family)) + attr(IFA_FLAGS, flags);
    if (local) {
        payload += attr(IFA_LOCAL, addressBytes(local, family));
    }
    return {RTM_NEWADDR, payload};
}

Reply genl(quint16 family, quint8 command, const QByteArray &attributes, quint16 flags = 0)
{
    return {family, bytes(genlmsghdr{command, 0, 0}) + attributes, flags};
}

QByteArray wifiChannel(quint32 frequency, quint32 width)
{
    return attr(NL80211_ATTR_WIPHY_FREQ, frequency) + attr(NL80211_ATTR_CHANNEL_WIDTH, width);
}

QByteArray wifiLink(quint8 id, const QByteArray &attrs)
{
    return nest(id + 21, attr(NL80211_ATTR_MLO_LINK_ID, id) + attrs);
}

Reply wifiInterface(int index, quint32 type, const QByteArray &name, const QByteArray &channel)
{
    return genl(Family, NL80211_CMD_NEW_INTERFACE,
                attr(NL80211_ATTR_IFINDEX, quint32(index)) + attr(NL80211_ATTR_IFTYPE, type)
                    + attr(NL80211_ATTR_SSID, name) + channel);
}

Reply wifiStation(int index, const QByteArray &station, const QByteArray &extra = {})
{
    return genl(Family, NL80211_CMD_NEW_STATION, attr(NL80211_ATTR_IFINDEX, quint32(index))
                    + nest(NL80211_ATTR_STA_INFO, station) + extra, NLM_F_MULTI);
}

Reply wifiFragment(int index, quint8 id, const QByteArray &station)
{
    return genl(Family, NL80211_CMD_NEW_STATION,
                attr(NL80211_ATTR_IFINDEX, quint32(index))
                    + nest(NL80211_ATTR_MLO_LINKS, wifiLink(id, nest(NL80211_ATTR_STA_INFO, station))), NLM_F_MULTI);
}

QByteArray rate(quint16 direction, quint16 shortValue, int generation = 0, quint32 longValue = 0)
{
    QByteArray body = attr(NL80211_RATE_INFO_BITRATE, shortValue);
    if (longValue) {
        body += attr(NL80211_RATE_INFO_BITRATE32, longValue);
    }
    if (generation) {
        constexpr int mcs[] = {NL80211_RATE_INFO_MCS, NL80211_RATE_INFO_VHT_MCS, NL80211_RATE_INFO_HE_MCS,
                               NL80211_RATE_INFO_EHT_MCS};
        body += attr(mcs[generation - 4], quint8(0));
    }
    return nest(direction, body);
}

struct Fixture {
    QTemporaryDir dir;
    SystemPaths paths{.root = dir.path(), .dataDirs = {}, .desktops = {}, .plasmaShell = {}};
    FakeTransport *routeSocket = nullptr, *wifiSocket = nullptr;
    QList<Reply> links, addresses, v4, v6;
    Reply wifi = wifiInterface(7, NL80211_IFTYPE_STATION, "fixture", wifiChannel(5180, NL80211_CHAN_WIDTH_80));
    QList<Reply> stations;
    QMap<QString, NetworkModel> models;
    quint64 rx = 9000000000ULL, tx = 18000000000ULL;
    std::chrono::nanoseconds now = 3s;
    NetworkCollector collector{paths, make(routeSocket), make(wifiSocket), [&] { return now; },
        [&](const QString &path) { return models.value(QFileInfo(path).fileName()); }};

    Fixture()
    {
        routeSocket->respond = [&](const Sent &sent) {
            switch (sent.header.nlmsg_type) {
            case RTM_GETLINK:
                if (sent.dump()) {
                    QVERIFY(sent.hasAttr(sizeof(ifinfomsg), IFLA_EXT_MASK));
                    const auto attr = decode<nlattr>(QByteArrayView(sent.body).sliced(sizeof(ifinfomsg)));
                    QCOMPARE(attr.nla_type, IFLA_EXT_MASK);
                    QCOMPARE(decode<quint32>(QByteArrayView(sent.body).sliced(sizeof(ifinfomsg) + NLA_HDRLEN)),
                             quint32(RTEXT_FILTER_SKIP_STATS));
                    routeSocket->dump(sent, links);
                } else {
                    routeSocket->reply(sent, counter(decode<ifinfomsg>(sent.body).ifi_index, rx, tx));
                }
                break;
            case RTM_GETADDR: routeSocket->dump(sent, addresses); break;
            case RTM_GETROUTE:
                routeSocket->dump(sent, decode<rtmsg>(sent.body).rtm_family == AF_INET ? v4 : v6);
                break;
            default: QFAIL("Unexpected route request");
            }
        };
        wifiSocket->respond = [&](const Sent &sent) {
            if (sent.header.nlmsg_type == GENL_ID_CTRL) {
                QCOMPARE(sent.command(), CTRL_CMD_GETFAMILY);
                wifiSocket->reply(sent, genl(GENL_ID_CTRL, CTRL_CMD_NEWFAMILY, attr(CTRL_ATTR_FAMILY_ID, Family)));
                return;
            }
            QCOMPARE(sent.header.nlmsg_type, Family);
            QVERIFY(sent.hasAttr(sizeof(genlmsghdr), NL80211_ATTR_IFINDEX));
            QVERIFY(!sent.hasAttr(sizeof(genlmsghdr), NL80211_ATTR_MAC));
            if (sent.command() == NL80211_CMD_GET_INTERFACE) {
                QVERIFY(!sent.dump());
                wifiSocket->reply(sent, wifi);
            } else {
                QCOMPARE(sent.command(), NL80211_CMD_GET_STATION);
                QVERIFY(sent.dump());
                wifiSocket->dump(sent, stations);
            }
        };
    }

    static std::unique_ptr<FakeTransport> make(FakeTransport *&stashed)
    {
        auto socket = std::make_unique<FakeTransport>();
        stashed = socket.get();
        return socket;
    }

    void file(const QString &relative, const QByteArray &contents)
    {
        const auto path = paths.path(relative);
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(contents), contents.size());
    }

    void field(const QString &name, const QString &field, const QByteArray &value)
    {
        file(u"sys/class/net/"_s + name + u'/' + field, value);
    }

    void device(const QString &name, int index, const QByteArray &devtype = {}, int arptype = ARPHRD_ETHER,
                const QString &bus = u"pci"_s, unsigned linkFlags = IFF_UP | IFF_RUNNING,
                const QByteArray &extras = {})
    {
        field(name, u"ifindex"_s, QByteArray::number(index));
        field(name, u"type"_s, QByteArray::number(arptype));
        field(name, u"flags"_s, "0x" + QByteArray::number(linkFlags, 16));
        field(name, u"uevent"_s, "IFINDEX=" + QByteArray::number(index) + '\n' + devtype + '\n');
        field(name, u"carrier"_s, "1");
        field(name, u"operstate"_s, "up");
        field(name, u"speed"_s, "2500");
        if (!bus.isEmpty()) {
            const auto device = u"sys/devices/"_s + bus + u'/' + QString::number(index);
            file(device + u"/power/runtime_status"_s, "active\n");
            QVERIFY(QFile::link(paths.path(device), paths.path(u"sys/class/net/"_s + name + u"/device"_s)));
        }
        links << link(index, linkFlags, arptype, extras);
    }

    void remove(const QString &name, int index)
    {
        QVERIFY(QDir(paths.path(u"sys/class/net/"_s + name)).removeRecursively());
        links.removeIf([&](const Reply &reply) { return decode<ifinfomsg>(reply.payload).ifi_index == index; });
    }
};
}

class NetworkDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void inventory();
    void linkState();
    void counterRawAndIdentity();
    void sleepingAndDown();
    void routes();
    void sourceSpecificIpv6Default();
    void addresses();
    void eui64();
    void names();
    void wifiGenerations_data();
    void wifiGenerations();
    void wifiGates();
    void missingWifiFamily();
    void wifiSignalAndNames();
    void wifiMultiLink();
    void nestedAttributes();
    void malformed_data();
    void malformed();
    void transactions();
    void watcher();
    void privacy();
    void wholeByteTotals_data();
    void wholeByteTotals();
    void byteTotals();
};

void NetworkDataTest::inventory()
{
    Fixture f;
    QVERIFY(f.collector.readInventory()->adapters.isEmpty());
    f.device(u"lo"_s, 1, {}, ARPHRD_LOOPBACK, {});
    f.device(u"bnep0"_s, 2, "DEVTYPE=bluetooth");
    f.device(u"wwan0"_s, 3, "DEVTYPE=wwan");
    f.device(u"can0"_s, 4, {}, ARPHRD_CAN);
    f.device(u"ib0"_s, 5, {}, ARPHRD_INFINIBAND);
    f.device(u"mon0"_s, 6, "DEVTYPE=wlan", ARPHRD_IEEE80211_RADIOTAP);
    f.device(u"hwsim0"_s, 7, "DEVTYPE=wlan", ARPHRD_ETHER, u"virtual/mac80211_hwsim"_s);
    f.device(u"veth0"_s, 8, {}, ARPHRD_ETHER, u"pci"_s, IFF_UP | IFF_RUNNING,
             nest(IFLA_LINKINFO, attr(IFLA_INFO_KIND, QByteArray("veth\0", 5))));
    f.device(u"noparent"_s, 9, {}, ARPHRD_ETHER, {});
    f.device(u"eth10"_s, 10, {}, ARPHRD_ETHER, u"usb"_s);
    f.device(u"eth2"_s, 11, {}, ARPHRD_ETHER, u"usb/rndis"_s);
    f.device(u"thunderbolt0"_s, 12, {}, ARPHRD_ETHER, u"thunderbolt"_s);
    f.device(u"wl2"_s, 13, {}, ARPHRD_ETHER, u"sdio"_s);
    f.device(u"wl0"_s, 14, "DEVTYPE=wlan");
    f.device(u"wl1"_s, 15, {}, ARPHRD_ETHER, u"usb"_s);
    const auto wi = f.paths.path(u"sys/class/net/wl2"_s);
    QVERIFY(QFile::link(f.paths.path(u"sys/devices/sdio/13"_s), wi + u"/phy80211"_s));
    QVERIFY(QDir().mkpath(f.paths.path(u"sys/class/net/wl1/wireless"_s)));
    const auto inv = f.collector.readInventory();
    QVERIFY(inv);
    QCOMPARE(inv->adapters.size(), 6);
    const QList<int> expected{11, 10, 12, 14, 15, 13};
    for (int i = 0; i < expected.size(); ++i) {
        QCOMPARE(inv->adapters[i].ifindex, expected[i]);
        QCOMPARE(inv->adapters[i].kind, i < 3 ? NetworkKind::Ethernet : NetworkKind::Wifi);
        QCOMPARE(inv->adapters[i].labelNumber, i % 3 + 1);
    }
    QCOMPARE(inv->defaultIfindex, 11);
}

void NetworkDataTest::linkState()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    f.device(u"eth1"_s, 3);
    f.field(u"eth1"_s, u"operstate"_s, "unknown");
    f.field(u"eth1"_s, u"speed"_s, "-1");
    f.device(u"eth2"_s, 4);
    f.field(u"eth2"_s, u"operstate"_s, "dormant");
    f.device(u"eth3"_s, 5, {}, ARPHRD_ETHER, u"pci"_s, 0);
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/net/eth3/carrier"_s)));
    f.device(u"eth4"_s, 6);
    f.field(u"eth4"_s, u"speed"_s, "0");
    f.device(u"eth5"_s, 7);
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/net/eth5/speed"_s)));
    f.device(u"eth6"_s, 8, {}, ARPHRD_ETHER, u"pci"_s, IFF_UP);
    f.field(u"eth6"_s, u"operstate"_s, "unknown");
    f.device(u"eth7"_s, 9);
    f.field(u"eth7"_s, u"carrier"_s, "0");
    const auto inv = f.collector.readInventory();
    QVERIFY(inv);
    const auto &entries = inv->adapters;
    QCOMPARE(entries.size(), 8);
    QCOMPARE(entries[0].speedMbps, 2500);
    QCOMPARE(entries[0].connected, true);
    for (int i = 1; i < entries.size(); ++i) {
        QVERIFY(!entries[i].speedMbps);
        QCOMPARE(entries[i].connected, i == 1 || i == 4 || i == 5);
    }
    QVERIFY(entries[3].adminDown);
}

void NetworkDataTest::counterRawAndIdentity()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    const auto inv = f.collector.readInventory();
    QVERIFY(inv);
    QCOMPARE(inv->adapters.front().labelNumber, 0);
    const auto raw = f.collector.readCounters(2);
    QVERIFY(raw);
    QCOMPARE(raw->receiveBytes, 9000000000ULL);
    QCOMPARE(raw->transmitBytes, 18000000000ULL);
    QCOMPARE(raw->ifindex, 2);
    QCOMPARE(raw->sampledAt, 3s);
    const auto &sent = f.routeSocket->sent.last();
    QCOMPARE(sent.header.nlmsg_type, RTM_GETLINK);
    QCOMPARE(decode<ifinfomsg>(sent.body).ifi_index, 2);
    QVERIFY(!sent.dump());

    QVERIFY(QDir(f.paths.path(u"sys/class/net"_s)).rename(u"eth0"_s, u"eth7"_s));
    QVERIFY(f.collector.readInventory());
    f.rx++;
    f.now += 2s;
    QCOMPARE(networkCounterChange(*raw, *f.collector.readCounters(2)), NetworkCounterChange::Continuous);
    f.rx = 0;
    const auto rollback = f.collector.readCounters(2);
    QCOMPARE(rollback->sampledAt, 5s);
    QCOMPARE(networkCounterChange(*raw, *rollback), NetworkCounterChange::Rollback);

    f.remove(u"eth7"_s, 2);
    f.device(u"eth7"_s, 2);
    QVERIFY(f.collector.readInventory());
    QCOMPARE(networkCounterChange(*raw, *f.collector.readCounters(2)), NetworkCounterChange::Registration);
    f.remove(u"eth7"_s, 2);
    f.device(u"eth7"_s, 3);
    QVERIFY(f.collector.readInventory());
    QCOMPARE(networkCounterChange(*raw, *f.collector.readCounters(3)), NetworkCounterChange::Registration);
    QVERIFY(!f.collector.readCounters(2));
}

void NetworkDataTest::sleepingAndDown()
{
    Fixture f;
    f.device(u"sleeping"_s, 2);
    f.file(u"sys/devices/pci/2/power/runtime_status"_s, "suspended\n");
    f.device(u"down"_s, 3, {}, ARPHRD_ETHER, u"pci"_s, 0);
    f.device(u"active"_s, 4);
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    QVERIFY(inventory->adapters[2].runtimeSuspended);
    QVERIFY(!inventory->adapters[2].speedMbps);
    QVERIFY(inventory->adapters[1].adminDown);
    f.routeSocket->sent.clear();
    constexpr std::array indexes{2, 3, 4};
    std::array<std::optional<NetworkCounters>, 3> output;
    f.collector.readCounters(indexes, output);
    QVERIFY(!output[0]);
    QVERIFY(!output[1]);
    QVERIFY(output[2]);
    QCOMPARE(f.routeSocket->sent.size(), 1);
    QCOMPARE(decode<ifinfomsg>(f.routeSocket->sent[0].body).ifi_index, 4);

    f.field(u"active"_s, u"flags"_s, "0x0\n");
    f.file(u"sys/devices/pci/2/power/runtime_status"_s, "active\n");
    f.routeSocket->sent.clear();
    QVERIFY(!f.collector.readCounters(4));
    QVERIFY(f.collector.readCounters(2));
    QCOMPARE(f.routeSocket->sent.size(), 1);
    QCOMPARE(decode<ifinfomsg>(f.routeSocket->sent[0].body).ifi_index, 2);
}

void NetworkDataTest::routes()
{
    Fixture f;
    f.device(u"lo"_s, 1, {}, ARPHRD_LOOPBACK, {});
    f.device(u"eth0"_s, 2);
    f.device(u"eth1"_s, 3);
    f.device(u"tun0"_s, 4, {}, ARPHRD_ETHER, {});
    f.device(u"eth2"_s, 5, {}, ARPHRD_ETHER, u"pci"_s, 0);
    QCOMPARE(f.collector.readInventory()->defaultIfindex, 2);
    f.v6 = {route(1, 0, AF_INET6, RT_TABLE_MAIN, RTN_UNREACHABLE), route(3, 1, AF_INET6)};
    QCOMPARE(f.collector.readInventory()->defaultIfindex, 3);
    f.v4 = {route(1, 0), route(4, 0), route(5, 0), route(2, 0, AF_INET, RT_TABLE_MAIN, RTN_BLACKHOLE),
            route(2, 1, AF_INET, RT_TABLE_MAIN, RTN_UNICAST, 24), route(2, 2, AF_INET, RT_TABLE_MAIN, RTN_UNICAST, 0, RTNH_F_DEAD),
            route(2, 7, AF_INET, RT_TABLE_MAIN, RTN_UNICAST, 0, RTNH_F_LINKDOWN), route(3, 10, AF_INET, 567)};
    QCOMPARE(f.collector.readInventory()->defaultIfindex, 3);
    f.v4 << route(2, 10);
    QCOMPARE(f.collector.readInventory()->defaultIfindex, 2);
    f.field(u"eth0"_s, u"carrier"_s, "0");
    QCOMPARE(f.collector.readInventory()->defaultIfindex, 3);
}

void NetworkDataTest::sourceSpecificIpv6Default()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    f.device(u"eth1"_s, 3);
    auto conditional = route(2, 1, AF_INET6);
    auto header = decode<rtmsg>(conditional.payload);
    header.rtm_src_len = 64;
    conditional.payload.replace(0, sizeof(header), bytes(header));
    conditional.payload += attr(RTA_SRC, addressBytes("2001:db8:1::", AF_INET6));
    f.v6 = {conditional, route(3, 100, AF_INET6)};

    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    QCOMPARE(inventory->defaultIfindex, 3);
}

void NetworkDataTest::addresses()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    f.device(u"eth1"_s, 3);
    f.addresses = {
        addr(2, "192.0.2.17", 0, "10.0.0.2"), addr(2, "10.0.0.2", 0, "198.51.100.3"),
        addr(2, "100.64.0.1"), addr(2, "100.127.255.254"), addr(2, "100.128.0.1"), addr(2, "100.63.255.254"),
        addr(2, "172.16.0.1"), addr(2, "172.31.0.1"), addr(2, "172.15.0.1"), addr(2, "172.32.0.1"),
        addr(2, "192.168.0.1"), addr(2, "169.254.0.1"), addr(2, "127.0.0.1"), addr(2, "0.0.0.0"),
        addr(2, "224.0.0.1"), addr(2, "255.255.255.255"), addr(2, "203.0.113.2"),
        addr(2, "fc00::9"), addr(2, "fd00::2", IFA_F_TEMPORARY), addr(2, "fc00::1", IFA_F_DEPRECATED),
        addr(2, "fe80::f"), addr(2, "fe80::2"), addr(2, "fe80::1", IFA_F_TEMPORARY),
        addr(2, "febf::1"), addr(2, "fec0::1"), addr(2, "fd00::3", IFA_F_TENTATIVE),
        addr(2, "fe80::3", IFA_F_DADFAILED), addr(2, "::ffff:10.0.0.2"), addr(2, "2001:db8::2"),
        addr(2, "ff02::1"), addr(2, "::1"), addr(2, "::"),
        addr(2, "fe80::100", 0, "fd00::100"), addr(3, "203.0.113.5"), addr(3, "2001:db8::5"),
        addr(99, "10.0.0.1"),
    };
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    const auto &adapters = inventory->adapters;
    QVERIFY(adapters[1].addresses.isEmpty());
    QStringList texts;
    for (const auto &address : adapters.front().addresses) {
        QVERIFY(!address.text.contains(u'%'));
        texts << address.text;
    }
    const QStringList expected{u"10.0.0.2"_s, u"100.64.0.1"_s, u"100.127.255.254"_s, u"169.254.0.1"_s,
        u"172.16.0.1"_s, u"172.31.0.1"_s, u"192.168.0.1"_s, u"fc00::9"_s, u"fd00::100"_s,
        u"fd00::2"_s, u"fe80::2"_s, u"fe80::f"_s, u"febf::1"_s, u"fe80::1"_s, u"fc00::1"_s};
    QCOMPARE(texts, expected);
}

void NetworkDataTest::eui64()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    f.addresses = {addr(2, "fe80::200:5eff:fe00:5301"), addr(2, "fd00::200:5eff:fe00:5301"), addr(2, "fe80::200:5efe:fe00:5301")};
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    QCOMPARE(inventory->adapters.front().addresses.size(), 1);
    QCOMPARE(inventory->adapters.front().addresses.front().text, u"fe80::200:5efe:fe00:5301"_s);
}

void NetworkDataTest::names()
{
    Fixture f;
    struct Name { QString vendor, model, shortName; };
    // systemd 20-pci-vendor-model.hwdb:41208,41964,62865,63174,63177,70473,106272
    // and 20-usb-vendor-model.hwdb:36009. Include model vendor repeats.
    const std::array corpus{
        Name{u"Intel Corporation"_s, u"Intel Wi-Fi 6E(802.11ax) AX210/AX1675* 2x2 [Typhoon Peak]"_s,
            u"Intel Wi-Fi 6E(802.11ax) AX210/AX1675* 2x2 [Typhoon Peak]"_s},
        Name{u"Realtek Semiconductor Co., Ltd."_s, u"RTL8852BE PCIe 802.11ax Wireless Network Controller [1T1R]"_s,
            u"Realtek RTL8852BE PCIe 802.11ax Wireless Network Controller [1T1R]"_s},
        Name{u"MediaTek Inc."_s, u"MediaTek MT7925 (RZ717) Wi-Fi 7 160MHz"_s, u"MediaTek MT7925 (RZ717) Wi-Fi 7 160MHz"_s},
        Name{u"Qualcomm Atheros"_s, u"AR242x / AR542x Wireless Network Adapter (PCI-Express)"_s,
            u"Qualcomm Atheros AR242x / AR542x Wireless Network Adapter (PCI-Express)"_s},
        Name{u"Broadcom Inc. and subsidiaries"_s, u"BCM43224 802.11a/b/g/n"_s, u"Broadcom BCM43224 802.11a/b/g/n"_s},
        Name{u"Example Electronics Corp."_s, u"Example USB Ethernet"_s, u"Example USB Ethernet"_s},
        Name{u"Example Technologies"_s, u"Controller"_s, u"Example Controller"_s},
    };
    for (size_t i = 0; i < corpus.size(); ++i) {
        const auto name = u"fixture"_s + QString::number(i);
        f.device(name, int(i) + 2);
        f.models[name] = {corpus[i].vendor, corpus[i].model};
    }
    f.device(u"enx00005e005301"_s, 20);
    f.device(u"wlx00005e005302"_s, 21, "DEVTYPE=wlan");
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    QVERIFY(inventory->adapters[0].model.isEmpty());
    for (size_t i = 0; i < corpus.size(); ++i) {
        const auto &name = inventory->adapters[i + 1];
        QCOMPARE(name.model, corpus[i].shortName);
        QCOMPARE(name.fullModel, corpus[i].vendor + u' ' + corpus[i].model);
    }
    QVERIFY(inventory->adapters.back().fullModel.isEmpty());

    Fixture usb;
    usb.device(u"usb0"_s, 2, {}, ARPHRD_ETHER, u"usb"_s);
    usb.device(u"eth1"_s, 3);
    QVERIFY(QDir().mkpath(usb.paths.path(u"sys/bus/usb"_s)));
    QVERIFY(QFile::link(usb.paths.path(u"sys/bus/usb"_s), usb.paths.path(u"sys/devices/usb/2/subsystem"_s)));
    usb.file(u"sys/devices/usb/2/product"_s, "Fixture USB Network\n");
    FakeTransport *routeSocket = nullptr, *genericSocket = nullptr;
    auto route = Fixture::make(routeSocket);
    routeSocket->respond = [&](const Sent &sent) {
        routeSocket->dump(sent, sent.header.nlmsg_type == RTM_GETLINK ? usb.links : QList<Reply>{});
    };
    NetworkCollector noUdev(usb.paths, std::move(route), Fixture::make(genericSocket));
    const auto fallback = noUdev.readInventory();
    QVERIFY(fallback);
    QVERIFY(fallback->adapters.front().model.isEmpty());
    QCOMPARE(fallback->adapters.back().model, u"Fixture USB Network"_s);
}

void NetworkDataTest::wifiGenerations_data()
{
    QTest::addColumn<int>("generation");
    QTest::addColumn<quint32>("frequency");
    QTest::addColumn<int>("band");
    QTest::newRow("802.11n") << 4 << 2412U << int(WifiBand::GHz24);
    QTest::newRow("802.11ac") << 5 << 5180U << int(WifiBand::GHz5);
    QTest::newRow("802.11ax") << 6 << 5180U << int(WifiBand::GHz5);
    QTest::newRow("802.11ax-6GHz") << 7 << 6135U << int(WifiBand::GHz6);
    QTest::newRow("802.11be") << 8 << 6135U << int(WifiBand::GHz6);
    QTest::newRow("802.11a") << 0 << 5180U << int(WifiBand::GHz5);
    QTest::newRow("802.11b-g") << 0 << 2412U << int(WifiBand::GHz24);
    QTest::newRow("802.11ad") << 0 << 58320U << int(WifiBand::GHz60);
}

void NetworkDataTest::wifiGenerations()
{
    QFETCH(int, generation);
    QFETCH(quint32, frequency);
    QFETCH(int, band);
    Fixture f;
    f.device(u"wlan0"_s, 7, "DEVTYPE=wlan");
    QVERIFY(f.collector.readInventory());
    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, "test", wifiChannel(frequency, NL80211_CHAN_WIDTH_80));
    f.stations = {wifiStation(7, rate(NL80211_STA_INFO_RX_BITRATE, 360, generation >= 7 ? generation - 1 : generation, 86471))};
    const auto current = f.collector.readWifi(7);
    QVERIFY(current);
    QCOMPARE(current->band, WifiBand(band));
    QCOMPARE(current->receiveKbps, 8647100U);
    QCOMPARE(current->widthMHz, 80);
    QVERIFY(!current->transmitKbps);
    if (generation == 0) {
        QVERIFY(!current->generation);
    } else {
        QCOMPARE(current->generation, generation == 7 ? WifiGeneration::Wifi6E
                                      : generation == 8 ? WifiGeneration::Wifi7 : WifiGeneration(generation));
    }
    f.stations = {wifiStation(7, rate(NL80211_STA_INFO_TX_BITRATE, 360))};
    const auto idle = f.collector.readWifi(7);
    QVERIFY(idle);
    QCOMPARE(idle->transmitKbps, 36000U);
    QCOMPARE(idle->generation, current->generation);
    QCOMPARE(f.wifiSocket->sent.size(), 5);
    QVERIFY(!f.wifiSocket->sent[2].hasAttr(sizeof(genlmsghdr), StaDumpLinkStats));

    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, "other-fixture", {});
    QVERIFY(!f.collector.readWifi(7)->generation);
}

void NetworkDataTest::wifiGates()
{
    Fixture f;
    f.device(u"wifi"_s, 7, "DEVTYPE=wlan");
    QVERIFY(f.collector.readInventory());
    for (const auto type : {NL80211_IFTYPE_AP, NL80211_IFTYPE_P2P_GO, NL80211_IFTYPE_MESH_POINT, NL80211_IFTYPE_ADHOC}) {
        f.wifi = wifiInterface(7, type, "fixture", {});
        QVERIFY(!f.collector.readWifi(7));
    }
    f.wifi = wifiInterface(8, NL80211_IFTYPE_STATION, "fixture", {});
    QVERIFY(!f.collector.readWifi(7));
    QCOMPARE(f.wifiSocket->sent.size(), 6);
    for (qsizetype i = 1; i < f.wifiSocket->sent.size(); ++i) {
        QCOMPARE(f.wifiSocket->sent[i].command(), NL80211_CMD_GET_INTERFACE);
    }
    f.wifi = wifiInterface(7, NL80211_IFTYPE_P2P_CLIENT, "fixture", {});
    constexpr auto tdls = 1U << NL80211_STA_FLAG_TDLS_PEER;
    f.stations = {wifiStation(7, attr(NL80211_STA_INFO_STA_FLAGS, nl80211_sta_flag_update{tdls, tdls})
                             + attr(NL80211_STA_INFO_SIGNAL, qint8(-25))),
                  wifiStation(8, attr(NL80211_STA_INFO_SIGNAL, qint8(-20))),
                  wifiStation(7, attr(NL80211_STA_INFO_SIGNAL, qint8(-76)))};
    const auto accepted = f.collector.readWifi(7);
    QVERIFY(accepted);
    QCOMPARE(accepted->signalDbm, -76);
    QCOMPARE(accepted->signalBars, 1);
    QVERIFY(!accepted->band && !accepted->generation && !accepted->receiveKbps && !accepted->widthMHz);
    f.field(u"wifi"_s, u"flags"_s, "0x0");
    const auto before = f.wifiSocket->sent.size();
    QVERIFY(!f.collector.readWifi(7));
    QCOMPARE(f.wifiSocket->sent.size(), before);
}

void NetworkDataTest::missingWifiFamily()
{
    Fixture f;
    f.device(u"wlan0"_s, 7, "DEVTYPE=wlan");
    QVERIFY(f.collector.readInventory());
    f.wifiSocket->respond = [&](const Sent &sent) {
        QCOMPARE(sent.command(), CTRL_CMD_GETFAMILY);
        nlmsgerr error{};
        error.error = -ENOENT;
        f.wifiSocket->reply(sent, {NLMSG_ERROR, bytes(error), 0});
    };
    QVERIFY(!f.collector.readWifi(7));
    QCOMPARE(f.wifiSocket->sent.size(), 1);
    QVERIFY(f.collector.readCounters(7));
}

void NetworkDataTest::wifiSignalAndNames()
{
    Fixture f;
    f.device(u"wlan0"_s, 7, "DEVTYPE=wlan");
    QVERIFY(f.collector.readInventory());
    QByteArray name = QByteArray("Fake\0", 5) + QByteArray::fromHex("ffe282ace280aee281a6") + "\tLab";
    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, name, {});
    f.stations = {wifiStation(7, attr(NL80211_STA_INFO_SIGNAL, qint8(0)) + attr(NL80211_STA_INFO_SIGNAL_AVG, qint8(-67))
                             + attr(NL80211_STA_INFO_BEACON_SIGNAL_AVG, qint8(-45)))};
    const auto sample = f.collector.readWifi(7);
    QVERIFY(sample);
    QCOMPARE(sample->networkName(), u"Fake\ufffd\u20acLab"_s);
    QCOMPARE(sample->signalDbm, -67);
    QCOMPARE(sample->signalBars, 3);
    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, QByteArray(8, '\0'), {});
    f.stations = {wifiStation(7, attr(NL80211_STA_INFO_BEACON_SIGNAL_AVG, qint8(-75)))};
    const auto hidden = f.collector.readWifi(7);
    QVERIFY(hidden);
    QVERIFY(hidden->networkName().isEmpty());
    QCOMPARE(hidden->signalBars, 2);
    f.stations = {wifiStation(7, attr(NL80211_STA_INFO_SIGNAL, qint8(-55)))};
    QCOMPARE(f.collector.readWifi(7)->signalBars, 4);
    f.stations = {wifiStation(7, attr(NL80211_STA_INFO_SIGNAL, qint8(0)))};
    QVERIFY(!f.collector.readWifi(7)->signalDbm);
    QCOMPARE(f.collector.readWifi(7)->signalBars, 0);
    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, QByteArray(32, char(0xff)), {});
    const auto malformed = f.collector.readWifi(7);
    QVERIFY(malformed);
    QCOMPARE(malformed->networkName(), QString(32, u'\ufffd'));
}

void NetworkDataTest::wifiMultiLink()
{
    Fixture f;
    f.device(u"wlan0"_s, 7, "DEVTYPE=wlan");
    QVERIFY(f.collector.readInventory());
    const auto rx = [](quint32 speed, quint64 traffic, quint32 inactive, qint8 signal) {
        return rate(NL80211_STA_INFO_RX_BITRATE, 0, 7, speed)
            + attr(NL80211_STA_INFO_RX_BYTES64, traffic) + attr(NL80211_STA_INFO_INACTIVE_TIME, inactive)
            + attr(NL80211_STA_INFO_SIGNAL, signal);
    };
    const auto channel0 = wifiLink(0, wifiChannel(5180, NL80211_CHAN_WIDTH_80));
    const auto channel2 = wifiLink(2, wifiChannel(6135, NL80211_CHAN_WIDTH_320));
    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, "fixture", nest(NL80211_ATTR_MLO_LINKS, channel2));
    f.stations = {wifiStation(7, rx(94000, 500, 42, -68))};
    const auto single = f.collector.readWifi(7);
    QVERIFY(single);
    QCOMPARE(single->linkCount, 1);
    QCOMPARE(single->linkId, 2);
    QCOMPARE(single->band, WifiBand::GHz6);
    QCOMPARE(single->widthMHz, 320);
    QCOMPARE(single->generation, WifiGeneration::Wifi7);
    QCOMPARE(single->signalDbm, -68);
    QVERIFY(!f.wifiSocket->sent.last().hasAttr(sizeof(genlmsghdr), StaDumpLinkStats));

    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, "fixture", nest(NL80211_ATTR_MLO_LINKS, channel2 + channel0));
    f.stations = {wifiStation(7, rx(94000, 500, 42, -20))};
    const auto incomplete = f.collector.readWifi(7);
    QVERIFY(incomplete);
    QCOMPARE(incomplete->linkCount, 2);
    QVERIFY(!incomplete->linkId && !incomplete->band && !incomplete->signalDbm);
    QVERIFY(f.wifiSocket->sent.last().hasAttr(sizeof(genlmsghdr), StaDumpLinkStats));

    auto fill = [&](quint64 firstBytes, quint32 firstInactive, quint32 firstSpeed, quint32 secondInactive) {
        constexpr auto tdls = 1U << NL80211_STA_FLAG_TDLS_PEER;
        f.stations = {wifiStation(7, rx(94000, 800, 2, -20)), wifiFragment(7, 2, rx(90001, 500, secondInactive, -65)),
            wifiFragment(8, 2, rx(90099, 700, 0, -11)),
            wifiFragment(7, 0, rx(firstSpeed, firstBytes, firstInactive, -70)),
            wifiStation(7, attr(NL80211_STA_INFO_STA_FLAGS, nl80211_sta_flag_update{tdls, tdls})),
            wifiFragment(7, 0, rx(99999, 60000, 0, -20))};
    };
    fill(100, 42, 88001, 2);
    QCOMPARE(f.collector.readWifi(7)->linkId, 2); // Inactivity.
    fill(101, 42, 88001, 2);
    const auto active = f.collector.readWifi(7);
    QCOMPARE(active->linkId, 0); // More active since the prior tick.
    QCOMPARE(active->band, WifiBand::GHz5);
    QCOMPARE(active->widthMHz, 80);
    QCOMPARE(active->receiveKbps, 8800100U);
    QCOMPARE(active->signalDbm, -70);
    fill(101, 2, 88001, 2);
    QCOMPARE(f.collector.readWifi(7)->linkId, 2); // Rate.
    fill(101, 2, 90001, 2);
    QCOMPARE(f.collector.readWifi(7)->linkId, 0); // ID.
}

void NetworkDataTest::nestedAttributes()
{
    Fixture f;
    f.device(u"adapter"_s, 7, "DEVTYPE=wlan");
    QVERIFY(f.collector.readInventory());
    f.stations = {wifiStation(7, rate(NL80211_STA_INFO_RX_BITRATE, 540, 5) + attr(NL80211_STA_INFO_SIGNAL, qint8(-54)))};
    const auto wifi = f.collector.readWifi(7);
    QVERIFY(wifi);
    QCOMPARE(wifi->receiveKbps, 54000U);
    QCOMPARE(wifi->generation, WifiGeneration::Wifi5);
    QCOMPARE(wifi->signalDbm, -54);
}

void NetworkDataTest::malformed_data()
{
    QTest::addColumn<QByteArray>("bad");
    QTest::newRow("truncated-header") << QByteArray(3, '\0');
    QTest::newRow("zero-length") << bytes(nlattr{0, IFLA_MTU});
    QTest::newRow("short-length") << bytes(nlattr{3, IFLA_MTU});
    QTest::newRow("oversized") << bytes(nlattr{65535, IFLA_MTU});
    QTest::newRow("missing-padding") << (bytes(nlattr{5, IFLA_MTU}) + 'x');
    QTest::newRow("short-stats") << attr(IFLA_STATS64, quint32(0));
}

void NetworkDataTest::malformed()
{
    QFETCH(QByteArray, bad);
    Fixture f;
    f.device(u"eth0"_s, 2);
    QVERIFY(f.collector.readInventory());
    f.routeSocket->respond = [&](const Sent &sent) {
        f.routeSocket->reply(sent, counter(2, 1, 2, bad));
    };
    QVERIFY(!f.collector.readCounters(2));
}

void NetworkDataTest::transactions()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    auto *socket = f.routeSocket;
    const auto normal = socket->respond;
    int dumps = 0;
    socket->respond = [&](const Sent &sent) {
        if (sent.header.nlmsg_type == RTM_GETLINK && sent.dump()) {
            if (dumps++ == 0) {
                auto reject = link(9);
                socket->dump(sent, {reject}, NLM_F_MULTI | NLM_F_DUMP_INTR);
                return;
            }
            // Several messages in one datagram, including a dump terminator.
            auto incoming = message(f.links.front(), sent.header.nlmsg_seq, Port)
                + message({NLMSG_DONE, bytes(0), NLM_F_MULTI}, sent.header.nlmsg_seq, Port);
            socket->frames.push_back({incoming});
        } else {
            normal(sent);
        }
    };
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    QCOMPARE(inventory->adapters.size(), 1);
    QCOMPARE(dumps, 2);

    socket->respond = [&](const Sent &sent) {
        socket->frames.push_back({message(counter(2, 1, 1), sent.header.nlmsg_seq + 1, Port)});
        socket->frames.push_back({message(counter(2, 2, 2), sent.header.nlmsg_seq, Port + 1)});
        socket->frames.push_back({message(counter(2, 3, 3), sent.header.nlmsg_seq, Port), 99});
        auto large = attr(100, QByteArray(35000, '\0'));
        socket->reply(sent, counter(2, 4, 4, large));
    };
    QCOMPARE(f.collector.readCounters(2)->receiveBytes, 4U);

    socket->respond = [&](const Sent &sent) {
        nlmsgerr error{};
        error.error = -EACCES;
        socket->reply(sent, {NLMSG_ERROR, bytes(error), 0});
    };
    QVERIFY(!f.collector.readCounters(2));
    socket->respond = nullptr;
    QVERIFY(!f.collector.readCounters(2));
    QVERIFY(socket->wait > 0ms && socket->wait <= 100ms);
    QVERIFY(!socket->active);

    socket->respond = [&](const Sent &sent) {
        auto malformed = message(counter(2, 11, 12), sent.header.nlmsg_seq, Port);
        malformed.resize(NLMSG_HDRLEN + 3);
        socket->frames.push_back({malformed});
    };
    QVERIFY(!f.collector.readCounters(2));
    QVERIFY(!socket->active);
    socket->respond = normal;
    QVERIFY(f.collector.readCounters(2));
}

void NetworkDataTest::watcher()
{
    Fixture f;
    f.device(u"eth0"_s, 2);
    f.device(u"hwsim0"_s, 3, {}, ARPHRD_ETHER, u"virtual/hwsim"_s);
    f.addresses = {addr(2, "10.1.2.3"), addr(2, "fd00::1")};
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    FakeTransport *events = nullptr;
    NetworkWatcher watcher(Fixture::make(events));
    QCOMPARE(watcher.descriptor(), -1);
    QVERIFY(watcher.open());
    QCOMPARE(watcher.descriptor(), 91);
    QCOMPARE(events->groups, quint32(RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR | RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE));
    events->event(link(3));
    events->event(link(99, IFF_UP, ARPHRD_ETHER, nest(IFLA_LINKINFO, attr(IFLA_INFO_KIND, QByteArray("bridge")))));
    events->event(addr(2, "10.1.2.3"));
    events->event(addr(2, "2001:db8::1"));
    events->event(addr(3, "fd00::1"));
    events->event(route(3, 0));
    events->event(route(2, 8, AF_INET, RT_TABLE_MAIN, RTN_UNICAST, 24));
    QVERIFY(!watcher.drain(*inventory));

    events->event(addr(2, "fd00::1", IFA_F_DEPRECATED));
    events->event(link(2));
    QVERIFY(watcher.drain(*inventory));
    QVERIFY(!watcher.drain(*inventory));
    events->event(addr(2, "fd00::1", IFA_F_TENTATIVE));
    QVERIFY(watcher.drain(*inventory));
    events->frames.push_back({message(route(2, 10, AF_INET6), 8, 13), 13});
    QVERIFY(!watcher.drain(*inventory));
    events->frames.push_back({message(route(2, 10, AF_INET6), 8, 13)});
    QVERIFY(watcher.drain(*inventory));
    events->event(link(11)); // New candidate requires worker validation.
    QVERIFY(watcher.drain(*inventory));
    auto removed = link(2);
    removed.type = RTM_DELLINK;
    events->event(removed);
    QVERIFY(watcher.drain(*inventory));
    events->frames.push_back({{}, 0, -ENOBUFS});
    QVERIFY(watcher.drain(*inventory));
    QVERIFY(!watcher.drain(*inventory));
    QCOMPARE(events->wait, 0ms);
    watcher.close();
    QCOMPARE(watcher.descriptor(), -1);
    QVERIFY(!watcher.drain(*inventory));
}

void NetworkDataTest::privacy()
{
    Fixture f;
    const auto hardwareName = u"00:00:5e:00:53:01"_s;
    f.device(u"enx00005e005301"_s, 7, "DEVTYPE=wlan", ARPHRD_ETHER, u"pci"_s,
             IFF_UP | IFF_RUNNING, attr(IFLA_ADDRESS, bytes(Hardware)));
    f.models[u"enx00005e005301"_s] = {u"Fixture"_s, hardwareName};
    f.addresses = {addr(7, "fe80::200:5eff:fe00:5301"), addr(7, "203.0.113.1")};
    const auto inventory = f.collector.readInventory();
    QVERIFY(inventory);
    const auto &adapter = inventory->adapters.front();
    QVERIFY(adapter.model.isEmpty() && adapter.fullModel.isEmpty() && adapter.addresses.isEmpty());

    f.wifi = wifiInterface(7, NL80211_IFTYPE_STATION, "FixtureLab", attr(NL80211_ATTR_MAC, bytes(Hardware))
        + attr(NL80211_ATTR_MLD_ADDR, bytes(Hardware)) + nest(NL80211_ATTR_MLO_LINKS, wifiLink(0,
            wifiChannel(6135, NL80211_CHAN_WIDTH_320) + attr(NL80211_ATTR_MAC, bytes(Hardware)))));
    f.stations = {wifiStation(7, attr(NL80211_STA_INFO_SIGNAL, qint8(-60)),
        attr(NL80211_ATTR_MAC, bytes(Hardware)) + attr(NL80211_ATTR_MLD_ADDR, bytes(Hardware)))};
    const auto wifi = f.collector.readWifi(7);
    QVERIFY(wifi);
    QCOMPARE(wifi->networkName(), u"FixtureLab"_s);
    QCOMPARE(wifi->signalDbm, -60);
    QCOMPARE(wifi->linkId, 0);
}

void NetworkDataTest::wholeByteTotals_data()
{
    QTest::addColumn<quint64>("count");
    QTest::addColumn<QString>("expected");
    QTest::newRow("empty") << quint64(0) << u"0 B"_s;
    QTest::newRow("whole") << quint64(321) << u"321 B"_s;
    QTest::newRow("last-before-kb") << quint64(1023) << u"1023 B"_s;
}

void NetworkDataTest::wholeByteTotals()
{
    QFETCH(quint64, count);
    QFETCH(QString, expected);
    QCOMPARE(readableSize(ByteSize{count}, QLocale::c()), expected);
}

void NetworkDataTest::byteTotals()
{
    const auto locale = QLocale::c();
    QCOMPARE(readableSize(ByteSize{1024}, locale), u"1.0 KB"_s);
    QCOMPARE(readableSize(ByteSize{1536}, locale), u"1.5 KB"_s);
    QCOMPARE(readableSize(ByteSize{1572864}, locale), u"1.5 MB"_s);
    QCOMPARE(readableSize(ByteSize{quint64(3) << 29}, locale), u"1.5 GB"_s);
    QCOMPARE(readableSize(ByteSize{quint64(3) << 39}, locale), u"1.5 TB"_s);
    QCOMPARE(readableSize(ByteSize{(quint64(1) << 40) - 1}, locale), u"1.0 TB"_s);
    QCOMPARE(readableSize(ByteSize{1536}, QLocale(u"de_DE"_s)), u"1,5 KB"_s);
    QCOMPARE(readableSize(quint64(1536), locale), u"1.5 MB"_s);
}

QTEST_GUILESS_MAIN(NetworkDataTest)
#include "netdata-test.moc"
