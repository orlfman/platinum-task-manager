// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "network/netdata.h"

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

namespace NetworkTestFixture
{
using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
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

class FakeTransport : public NetworkTransport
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
