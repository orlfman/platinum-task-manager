// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "netdata.h"
#include "netlink_p.h"
#include "data/samplefile_p.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringConverter>

#include <algorithm>
#include <arpa/inet.h>
#include <linux/genetlink.h>
#include <linux/if.h>
#include <linux/if_arp.h>
#include <linux/nl80211.h>
#include <linux/rtnetlink.h>
#include <limits>
#include <poll.h>
#include <sys/stat.h>
#include <tuple>

#ifdef PTM_HAVE_LIBUDEV
#include <libudev.h>
#endif

namespace About
{
namespace
{
using namespace Detail::Netlink;
using namespace Qt::StringLiterals;
using namespace std::chrono;
using Detail::Fd;
using Detail::number;

class KernelTransport final : public NetworkTransport
{
public:
    explicit KernelTransport(int protocol) : m_protocol(protocol) {}

    bool open(quint32 groups) override
    {
        if (descriptor() >= 0) {
            return true;
        }
        Fd fd;
        fd.reset(::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, m_protocol));
        sockaddr_nl local{};
        local.nl_family = AF_NETLINK;
        local.nl_groups = groups;
        socklen_t length = sizeof(local);
        if (fd.value < 0 || ::bind(fd.value, reinterpret_cast<sockaddr *>(&local), length) != 0
            || ::getsockname(fd.value, reinterpret_cast<sockaddr *>(&local), &length) != 0
            || length != sizeof(local) || local.nl_family != AF_NETLINK) {
            return false;
        }
        m_port = local.nl_pid;
        m_fd = std::move(fd);
        return true;
    }

    void close() override { m_fd.reset(); }
    int descriptor() const override { return m_fd.value; }
    quint32 port() const override { return m_port; }

    bool send(Bytes request) override
    {
        sockaddr_nl kernel{};
        kernel.nl_family = AF_NETLINK;
        return ::sendto(descriptor(), request.data(), request.size(), MSG_DONTWAIT,
                        reinterpret_cast<sockaddr *>(&kernel), sizeof(kernel)) == ssize_t(request.size());
    }

    int receive(std::vector<std::byte> &buffer, quint32 &sender, milliseconds timeout) override
    {
        const auto deadline = steady_clock::now() + timeout;
        ssize_t size;
        for (;;) {
            msghdr peek{};
            size = ::recvmsg(descriptor(), &peek, MSG_DONTWAIT | MSG_PEEK | MSG_TRUNC);
            if (size >= 0) {
                break;
            }
            const int error = errno;
            if (error != EAGAIN && error != EINTR) {
                return -error;
            }
            const auto left = ceil<milliseconds>(deadline - steady_clock::now());
            if (left <= 0ms) {
                return timeout == 0ms ? -EAGAIN : -ETIMEDOUT;
            }
            if (error == EINTR) {
                continue;
            }
            pollfd fd{descriptor(), POLLIN, 0};
            const int ready = ::poll(&fd, 1, int(left.count()));
            if (ready == 0) {
                return -ETIMEDOUT;
            }
            if (ready < 0 && errno != EINTR) {
                return -errno;
            }
        }

        if (size_t(size) > MaxDatagram) {
            // Consume an over-limit datagram without copying it.
            msghdr discard{};
            (void)::recvmsg(descriptor(), &discard, MSG_DONTWAIT | MSG_TRUNC);
            return -EMSGSIZE;
        }
        if (size_t(size) > buffer.size()) {
            buffer.resize(size);
        }
        sockaddr_nl origin{};
        iovec chunk{buffer.data(), buffer.size()};
        msghdr message{};
        message.msg_name = &origin;
        message.msg_namelen = sizeof(origin);
        message.msg_iov = &chunk;
        message.msg_iovlen = 1;
        const auto received = ::recvmsg(descriptor(), &message, MSG_DONTWAIT);
        if (received < 0) {
            return -errno;
        }
        if ((message.msg_flags & MSG_TRUNC) || message.msg_namelen != sizeof(origin) || origin.nl_family != AF_NETLINK) {
            explicit_bzero(buffer.data(), size_t(received));
            return -EBADMSG;
        }
        sender = origin.nl_pid;
        return int(received);
    }

private:
    Fd m_fd;
    int m_protocol;
    quint32 m_port = 0;
};

std::unique_ptr<NetworkTransport> transportOrKernel(std::unique_ptr<NetworkTransport> transport, int protocol)
{
    return transport ? std::move(transport) : networkKernelTransport(protocol);
}

QByteArray sysfs(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(4096).trimmed() : QByteArray();
}

int openField(Fd &fd, int directory, const char *path)
{
    const int result = ::openat(directory, path, O_RDONLY | O_CLOEXEC);
    if (result < 0) {
        return errno;
    }
    fd.reset(result);
    return 0;
}

struct AdapterFiles {
    Fd directory, flags, runtime;
    NetworkAdapter adapter;
    int runtimeError = 0;

    bool adminDown() const
    {
        char text[32];
        const auto size = ::pread(flags.value, text, sizeof(text), 0);
        if (size <= 0 || size >= ssize_t(sizeof(text))) {
            return true;
        }
        auto value = QByteArrayView(text, size).trimmed();
        if (value.startsWith("0x")) {
            value = value.sliced(2);
        }
        unsigned flags = 0;
        const auto [end, error] = std::from_chars(value.begin(), value.end(), flags, 16);
        return error != std::errc() || end != value.end() || !(flags & IFF_UP);
    }

    bool suspended() const
    {
        if (runtimeError) {
            return runtimeError != ENOENT;
        }
        char text[32];
        const auto size = ::pread(runtime.value, text, sizeof(text), 0);
        if (size <= 0 || size >= ssize_t(sizeof(text))) {
            return true;
        }
        const auto value = QByteArrayView(text, size).trimmed();
        return value != "active" && value != "unsupported";
    }
};

enum class DeviceType { Other, Wifi, Excluded };
DeviceType deviceType(const QString &path)
{
    QFile file(path + u"/uevent"_s);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
        return DeviceType::Other;
    }
    // uevent also has an INTERFACE line. Only interpret DEVTYPE.
    char text[4096];
    const auto size = file.read(text, sizeof(text));
    for (QByteArrayView rest(text, std::max<qint64>(size, 0)); !rest.isEmpty();) {
        const auto newline = rest.indexOf('\n');
        const auto entry = newline >= 0 ? rest.first(newline) : rest;
        if (entry == "DEVTYPE=wlan") {
            return DeviceType::Wifi;
        }
        if (entry == "DEVTYPE=bluetooth" || entry == "DEVTYPE=wwan") {
            return DeviceType::Excluded;
        }
        rest = newline >= 0 ? rest.sliced(newline + 1) : QByteArrayView{};
    }
    return DeviceType::Other;
}

QString stripVendorSuffix(QString vendor)
{
    static const QRegularExpression suffix(
        u"[, ]+(?:inc\\.? and subsidiaries|semiconductor (?:co\\.?[,]? ltd\\.?|corp\\.?|corporation)|"
        "electronics (?:corp\\.?|corporation)|co\\.?[,]? ltd\\.?|technologies|corporation|corp\\.?|inc\\.?|ltd\\.?|llc|gmbh|plc)$"_s,
        QRegularExpression::CaseInsensitiveOption);
    for (auto match = suffix.match(vendor); match.hasMatch(); match = suffix.match(vendor)) {
        vendor.truncate(match.capturedStart());
    }
    return vendor.trimmed();
}

bool containsHardwareName(const QString &value)
{
    static const QRegularExpression hardwareName(
        u"(?:^|[^a-z0-9])(?:(?:enx|wlx)[a-f0-9]{12}|(?:[a-f0-9]{2}[:-]){5}[a-f0-9]{2})(?:$|[^a-z0-9])"_s,
        QRegularExpression::CaseInsensitiveOption);
    return hardwareName.match(value).hasMatch();
}

void setModel(NetworkAdapter &adapter, NetworkModel name)
{
    name.vendor = name.vendor.simplified();
    name.model = name.model.simplified();
    if (containsHardwareName(name.vendor)) {
        name.vendor.clear();
    }
    if (name.model.isEmpty() || containsHardwareName(name.model)) {
        return;
    }
    const auto join = [](const QString &vendor, const QString &model) {
        return vendor.isEmpty() ? model : vendor + u' ' + model;
    };
    adapter.fullModel = join(name.vendor, name.model);
    const auto vendor = stripVendorSuffix(name.vendor);
    // Keep the hwdb model intact, including bracketed variants. See
    // systemd hwdb 20-pci-vendor-model.hwdb:41961–41964,62865,106272;
    // Mission Center magpie a5272b3c device_name.rs:88–143 takes the model whole.
    for (const auto &prefix : {name.vendor, vendor}) {
        if (!prefix.isEmpty() && name.model.startsWith(prefix, Qt::CaseInsensitive)
            && (name.model.size() == prefix.size()
                || QStringView(u" ,:-").contains(name.model[prefix.size()]))) {
            name.model.remove(0, prefix.size());
            while (!name.model.isEmpty() && QStringView(u" ,:-").contains(name.model.front())) {
                name.model.remove(0, 1);
            }
            break;
        }
    }
    adapter.model = name.model.isEmpty() ? vendor : join(vendor, name.model);
}

class ModelReader
{
public:
    NetworkModel read(const QString &adapterPath, const QString &devicePath, bool live)
    {
        NetworkModel name;
#ifdef PTM_HAVE_LIBUDEV
        if (live) {
            if (!m_udev) {
                m_udev.reset(udev_new());
            }
            if (m_udev) {
                const auto path = QFile::encodeName(QFileInfo(adapterPath).canonicalFilePath());
                const std::unique_ptr<udev_device, decltype(&udev_device_unref)> device(
                    udev_device_new_from_syspath(m_udev.get(), path.constData()), udev_device_unref);
                if (device) {
                    name.vendor = QString::fromUtf8(udev_device_get_property_value(device.get(), "ID_VENDOR_FROM_DATABASE"));
                    name.model = QString::fromUtf8(udev_device_get_property_value(device.get(), "ID_MODEL_FROM_DATABASE"));
                }
            }
        }
#else
        Q_UNUSED(adapterPath);
#endif
        if (name.model.isEmpty()) {
            // USB netdevs are children of either the USB device or one interface.
            QFileInfo bus(devicePath + u"/subsystem"_s);
            if (bus.isSymLink() && QFileInfo(bus.symLinkTarget()).fileName() == u"usb"_s) {
                QByteArray product = sysfs(devicePath + u"/product"_s);
                if (product.isEmpty()) {
                    product = sysfs(QFileInfo(devicePath).absolutePath() + u"/product"_s);
                }
                name.model = QString::fromUtf8(product);
            }
        }
        Q_UNUSED(live);
        return name;
    }

private:
#ifdef PTM_HAVE_LIBUDEV
    std::unique_ptr<udev, decltype(&udev_unref)> m_udev{nullptr, udev_unref};
#endif
};

bool naturalLess(QByteArrayView first, QByteArrayView second)
{
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    while (!first.isEmpty() && !second.isEmpty()) {
        if (digit(first.front()) && digit(second.front())) {
            const auto digits = [&](QByteArrayView value) {
                return std::find_if_not(value.begin(), value.end(), digit) - value.begin();
            };
            const auto numeric = [](QByteArrayView value) {
                while (value.size() > 1 && value.front() == '0') {
                    value = value.sliced(1);
                }
                return value;
            };
            const auto a = digits(first), b = digits(second);
            const auto x = numeric(first.first(a)), y = numeric(second.first(b));
            if (x.size() != y.size()) {
                return x.size() < y.size();
            }
            if (x != y) {
                return x < y;
            }
            if (a != b) {
                return a < b;
            }
            first = first.sliced(a);
            second = second.sliced(b);
        } else {
            if (first.front() != second.front()) {
                return uchar(first.front()) < uchar(second.front());
            }
            first = first.sliced(1);
            second = second.sliced(1);
        }
    }
    return first.size() < second.size();
}

struct Link {
    int ifindex;
    unsigned flags;
    unsigned type;
    bool hasKind = false;
};

std::optional<Link> parseLink(Bytes payload)
{
    auto info = read<ifinfomsg>(payload);
    if (!info || info->ifi_index <= 0) {
        return {};
    }
    Link link{info->ifi_index, info->ifi_flags, info->ifi_type};
    if (!attributes(payload.subspan(sizeof(*info)), [&](int attr, Bytes value) {
        if (attr != IFLA_LINKINFO) {
            return true;
        }
        return attributes(value, [&](int kind, Bytes) {
            link.hasKind |= kind == IFLA_INFO_KIND;
            return true;
        });
    })) {
        return {};
    }
    return link;
}

struct Address {
    std::array<unsigned char, 16> bytes{};
    NetworkAddressKind kind;
    bool deprecated, temporary, usable;

    char *format(char (&text)[INET6_ADDRSTRLEN]) const
    {
        // ksystemstats v6.8.4 RtNetlinkBackend.cpp:103–118 and btop v1.4.8
        // btop_collect.cpp:2937–2948 use numeric inet_ntop as well. Unlike
        // magpie a5272b3c ip.rs:94–117, this needs no NetworkManager.
        return ::inet_ntop(kind == NetworkAddressKind::IPv4 ? AF_INET : AF_INET6,
                           bytes.data(), text, sizeof(text)) ? text : nullptr;
    }
};

std::optional<NetworkAddressKind> addressKind(int family, Bytes value)
{
    const auto octet = [value](size_t index) { return std::to_integer<unsigned>(value[index]); };
    if (family == AF_INET && value.size() == 4) {
        const auto a = octet(0), b = octet(1);
        if (a == 10 || (a == 172 && (b & 0xf0) == 16) || (a == 192 && b == 168)
            || (a == 100 && (b & 0xc0) == 64) || (a == 169 && b == 254)) {
            return NetworkAddressKind::IPv4;
        }
    } else if (family == AF_INET6 && value.size() == 16) {
        if (octet(11) == 0xff && octet(12) == 0xfe) {
            return {};
        }
        if ((octet(0) & 0xfe) == 0xfc) {
            return NetworkAddressKind::IPv6UniqueLocal;
        }
        if (octet(0) == 0xfe && (octet(1) & 0xc0) == 0x80) {
            return NetworkAddressKind::IPv6LinkLocal;
        }
    }
    return {};
}

template <typename Visit>
bool parseAddress(Bytes payload, Visit visit)
{
    const auto info = read<ifaddrmsg>(payload);
    if (!info) {
        return false;
    }
    Bytes local, address;
    quint32 flags = info->ifa_flags;
    bool hasLocal = false;
    if (!attributes(payload.subspan(sizeof(*info)), [&](int attr, Bytes value) {
        switch (attr) {
        case IFA_LOCAL:
            hasLocal = true;
            local = value;
            break;
        case IFA_ADDRESS:
            address = value;
            break;
        case IFA_FLAGS:
            if (const auto full = scalar<quint32>(value)) {
                flags = *full;
            } else {
                return false;
            }
        }
        return true;
    })) {
        return false;
    }
    const auto value = hasLocal ? local : address;
    if (const auto kind = addressKind(info->ifa_family, value)) {
        Address entry{{}, *kind, bool(flags & IFA_F_DEPRECATED),
                      info->ifa_family == AF_INET6 && bool(flags & IFA_F_TEMPORARY),
                      !(flags & (IFA_F_DADFAILED | IFA_F_TENTATIVE))};
        std::memcpy(entry.bytes.data(), value.data(), value.size());
        visit(int(info->ifa_index), entry);
    }
    return true;
}

// rtnetlink expresses usable / non-reject default routes as RTN_UNICAST.
// RTNH_F_DEAD/LINKDOWN apply to the nexthop. Legacy /proc RTF_* flags
// are not part of the rtnetlink rtmsg ABI.
template <typename Visit>
bool parseDefaultRoute(Bytes payload, int family, Visit visit)
{
    const auto info = read<rtmsg>(payload);
    if (!info) {
        return false;
    }
    if ((family != AF_UNSPEC && info->rtm_family != family)
        || (info->rtm_family != AF_INET && info->rtm_family != AF_INET6)
        || info->rtm_dst_len || info->rtm_src_len || info->rtm_type != RTN_UNICAST
        || (info->rtm_flags & (RTNH_F_DEAD | RTNH_F_LINKDOWN | RTM_F_CLONED))) {
        return true;
    }
    quint32 metric = 0;
    int output = 0;
    Bytes multipath;
    bool nonzeroDestination = false;
    if (!attributes(payload.subspan(sizeof(*info)), [&](int attr, Bytes value) {
        switch (attr) {
        case RTA_OIF:
            if (const auto encoded = scalar<int>(value)) {
                output = *encoded;
                break;
            }
            return false;
        case RTA_PRIORITY:
            if (const auto encoded = scalar<quint32>(value)) {
                metric = *encoded;
                break;
            }
            return false;
        case RTA_DST:
            nonzeroDestination = std::ranges::any_of(value, [](std::byte byte) { return byte != std::byte{}; });
            break;
        case RTA_MULTIPATH:
            multipath = value;
            break;
        }
        return true;
    })) {
        return false;
    }
    if (nonzeroDestination) {
        return true;
    }
    if (output > 0) {
        visit(output, metric);
    }
    return walk(multipath, &rtnexthop::rtnh_len, [&](const rtnexthop &hop, Bytes data) {
        if (hop.rtnh_ifindex > 0 && !(hop.rtnh_flags & (RTNH_F_DEAD | RTNH_F_LINKDOWN))) {
            visit(hop.rtnh_ifindex, metric);
        }
        return attributes(data, [](int, Bytes) { return true; });
    });
}

constexpr size_t WifiLinks = 16;
// Linux 7.3 nl80211 UAPI. The installed userspace header predates this flag.
// Its value is an ABI number, so older headers can build the optional request.
constexpr quint16 StaDumpLinkStats = 367;

struct WifiChannel {
    std::optional<WifiBand> band;
    std::optional<int> widthMHz;
};

std::optional<WifiBand> bandFor(quint32 frequency)
{
    if (frequency >= 2400 && frequency < 2500) {
        return WifiBand::GHz24;
    }
    if (frequency >= 4900 && frequency < 5925) {
        return WifiBand::GHz5;
    }
    if (frequency >= 5925 && frequency <= 7125) {
        return WifiBand::GHz6;
    }
    if (frequency >= 56160 && frequency <= 70200) {
        return WifiBand::GHz60;
    }
    return {};
}

std::optional<int> widthFor(quint32 value)
{
    switch (value) {
    case NL80211_CHAN_WIDTH_20_NOHT:
    case NL80211_CHAN_WIDTH_20: return 20;
    case NL80211_CHAN_WIDTH_40: return 40;
    case NL80211_CHAN_WIDTH_80: return 80;
    case NL80211_CHAN_WIDTH_80P80:
    case NL80211_CHAN_WIDTH_160: return 160;
    case NL80211_CHAN_WIDTH_320: return 320;
    case NL80211_CHAN_WIDTH_5: return 5;
    case NL80211_CHAN_WIDTH_10: return 10;
    case NL80211_CHAN_WIDTH_1: return 1;
    case NL80211_CHAN_WIDTH_2: return 2;
    case NL80211_CHAN_WIDTH_4: return 4;
    case NL80211_CHAN_WIDTH_8: return 8;
    case NL80211_CHAN_WIDTH_16: return 16;
    }
    return {};
}

void channelAttr(WifiChannel &data, int attr, Bytes value)
{
    if (attr == NL80211_ATTR_WIPHY_FREQ) {
        if (const auto frequency = scalar<quint32>(value)) {
            data.band = bandFor(*frequency);
        }
    } else if (attr == NL80211_ATTR_CHANNEL_WIDTH) {
        if (const auto width = scalar<quint32>(value)) {
            data.widthMHz = widthFor(*width);
        }
    }
}

template <typename Visit>
bool wifiLinks(Bytes data, Visit visit)
{
    // Array element type is not the link ID. The ID is a u8 in each nest.
    // See iw v6.17 iw-station.c:658–668 and Linux nl80211.c:4892–4928.
    return attributes(data, [&](int, Bytes link) {
        std::optional<quint8> id;
        if (!attributes(link, [&](int attr, Bytes value) {
            if (attr == NL80211_ATTR_MLO_LINK_ID) {
                id = scalar<quint8>(value);
            }
            return true;
        })) {
            return false;
        }
        return !id || *id >= WifiLinks || visit(*id, link);
    });
}

struct Interface {
    quint32 type = NL80211_IFTYPE_UNSPECIFIED;
    WifiChannel channel;
    std::array<std::optional<WifiChannel>, WifiLinks> links;
    std::array<char16_t, 32> name{};
    qsizetype nameSize = 0;
};

qsizetype sanitizeNetworkName(Bytes value, std::array<char16_t, 32> &name)
{
    if (value.empty() || value.size() > name.size()) {
        return 0;
    }
    // Qt's UTF-8 decoder writes into caller storage and replaces invalid
    // sequences. Reserve its extra conversion space before filtering.
    char16_t decoded[34];
    QStringDecoder utf8(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    auto *end = utf8.appendToBuffer(decoded, QByteArrayView(reinterpret_cast<const char *>(value.data()), value.size()));
    qsizetype size = 0;
    for (auto *p = decoded; p != end; ++p) {
        const auto c = *p;
        if (QChar(c).category() == QChar::Other_Control || c == 0x061c || c == 0x200e
            || c == 0x200f || (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x206f)
            || c == 0x2028 || c == 0x2029) {
            continue;
        }
        name[size++] = c;
    }
    return size;
}

struct Rate {
    std::optional<quint32> kbps;
    int generation = 0;
};

bool parseRate(Bytes data, Rate &rate)
{
    std::optional<quint16> shortRate;
    std::optional<quint32> longRate;
    if (!attributes(data, [&](int attr, Bytes value) {
        switch (attr) {
        case NL80211_RATE_INFO_BITRATE:
            shortRate = scalar<quint16>(value);
            break;
        case NL80211_RATE_INFO_BITRATE32:
            longRate = scalar<quint32>(value);
            break;
        case NL80211_RATE_INFO_MCS:
        case NL80211_RATE_INFO_VHT_MCS:
        case NL80211_RATE_INFO_HE_MCS:
        case NL80211_RATE_INFO_EHT_MCS:
            if (scalar<quint8>(value)) {
                const int generation = attr == NL80211_RATE_INFO_EHT_MCS ? 7
                    : attr == NL80211_RATE_INFO_HE_MCS ? 6 : attr == NL80211_RATE_INFO_VHT_MCS ? 5 : 4;
                rate.generation = std::max(rate.generation, generation);
            }
            break;
        }
        return true;
    })) {
        return false;
    }
    // The ABI is in 100 kbit/s. iw v6.17 iw-station.c:203–226 prefers the
    // 32-bit attribute whenever present too.
    const quint32 raw = longRate.value_or(shortRate.value_or(0));
    if (raw && raw <= std::numeric_limits<quint32>::max() / 100) {
        rate.kbps = raw * 100;
    }
    return true;
}

struct StationTraffic {
    std::optional<quint64> rxBytes, txBytes, rxPackets, txPackets;

    bool increasedFrom(const StationTraffic &previous) const
    {
        const auto increased = [](auto now, auto before) { return now && before && *now > *before; };
        return increased(rxBytes, previous.rxBytes) || increased(txBytes, previous.txBytes)
            || increased(rxPackets, previous.rxPackets) || increased(txPackets, previous.txPackets);
    }
};

struct Station {
    Rate rx, tx;
    std::optional<int> signal;
    std::optional<quint32> inactiveMs, connectedSeconds;
    StationTraffic traffic;
    bool tdls = false;
};

bool parseStation(Bytes data, Station &station)
{
    std::optional<int> instant, average, beacon;
    std::optional<quint32> rxBytes, txBytes;
    const auto signal = [](Bytes value) -> std::optional<int> {
        const auto dbm = scalar<qint8>(value);
        return dbm && *dbm != 0 ? std::optional<int>(*dbm) : std::nullopt;
    };
    if (!attributes(data, [&](int attr, Bytes value) {
        switch (attr) {
        case NL80211_STA_INFO_RX_BITRATE: return parseRate(value, station.rx);
        case NL80211_STA_INFO_TX_BITRATE: return parseRate(value, station.tx);
        case NL80211_STA_INFO_SIGNAL: instant = signal(value); break;
        case NL80211_STA_INFO_SIGNAL_AVG: average = signal(value); break;
        case NL80211_STA_INFO_BEACON_SIGNAL_AVG: beacon = signal(value); break;
        case NL80211_STA_INFO_INACTIVE_TIME: station.inactiveMs = scalar<quint32>(value); break;
        case NL80211_STA_INFO_CONNECTED_TIME: station.connectedSeconds = scalar<quint32>(value); break;
        case NL80211_STA_INFO_RX_BYTES: rxBytes = scalar<quint32>(value); break;
        case NL80211_STA_INFO_TX_BYTES: txBytes = scalar<quint32>(value); break;
        case NL80211_STA_INFO_RX_BYTES64: station.traffic.rxBytes = scalar<quint64>(value); break;
        case NL80211_STA_INFO_TX_BYTES64: station.traffic.txBytes = scalar<quint64>(value); break;
        case NL80211_STA_INFO_RX_PACKETS: station.traffic.rxPackets = scalar<quint32>(value); break;
        case NL80211_STA_INFO_TX_PACKETS: station.traffic.txPackets = scalar<quint32>(value); break;
        case NL80211_STA_INFO_STA_FLAGS:
            if (const auto flags = scalar<nl80211_sta_flag_update>(value)) {
                constexpr auto tdls = 1U << NL80211_STA_FLAG_TDLS_PEER;
                station.tdls = (flags->mask & flags->set & tdls) != 0;
            }
            break;
        }
        return true;
    })) {
        return false;
    }
    station.signal = instant ? instant : average ? average : beacon;
    if (!station.traffic.rxBytes) {
        station.traffic.rxBytes = rxBytes;
    }
    if (!station.traffic.txBytes) {
        station.traffic.txBytes = txBytes;
    }
    return true;
}

int signalBars(int dbm)
{
    // Mission Center v1.2.0 perf_network.rs:356–369 uses four quartiles of
    // NetworkManager Strength (magpie a5272b3c wireless.rs:102–115). NM
    // 1.58.1 NM-1.0.gir:854–858 documents percent; these are PTM's dBm cutoffs.
    if (dbm >= -55) {
        return 4;
    }
    if (dbm >= -67) {
        return 3;
    }
    return dbm >= -75 ? 2 : 1;
}

struct Connection {
    int ifindex = 0;
    quint64 registration = 0;
    std::array<char16_t, 32> name{};
    qsizetype nameSize = 0;
    std::optional<quint32> connectedSeconds;
    std::optional<WifiGeneration> generation;
    std::array<StationTraffic, WifiLinks> traffic;
};

Request wifiRequest(quint8 command, int ifindex)
{
    Request request;
    request.append(genlmsghdr{command, 0, 0});
    request.attr(NL80211_ATTR_IFINDEX, quint32(ifindex));
    return request;
}

template <typename Visit>
bool visitWifi(Bytes payload, quint8 expected, int ifindex, Visit visit)
{
    const auto header = read<genlmsghdr>(payload);
    if (!header) {
        return false;
    }
    if (header->cmd != expected) {
        return true;
    }
    const auto data = payload.subspan(sizeof(*header));
    const auto index = quint32(ifindex);
    bool matches = false;
    if (!attributes(data, [&](int attr, Bytes value) {
        if (attr == NL80211_ATTR_IFINDEX) {
            matches = scalar<quint32>(value) == index;
        }
        return true;
    })) {
        return false;
    }
    return !matches || visit(data);
}

struct StationDump {
    std::optional<Station> aggregate;
    std::array<std::optional<Station>, WifiLinks> links;
    bool acceptLinkFragments = false;

    bool add(Bytes data)
    {
        std::optional<Station> station;
        std::optional<quint8> id;
        Bytes nestedLinks;
        if (!attributes(data, [&](int attr, Bytes value) {
            if (attr == NL80211_ATTR_STA_INFO) {
                return parseStation(value, station.emplace());
            }
            if (attr == NL80211_ATTR_MLO_LINKS) {
                nestedLinks = value;
            }
            if (attr == NL80211_ATTR_MLO_LINK_ID) {
                id = scalar<quint8>(value);
            }
            return true;
        })) {
            return false;
        }
        if (station && (station->tdls || !id)) {
            // Per-link fragments follow their aggregate peer in the dump
            // (Linux nl80211.c:9087–9121). A TDLS peer may have fragments too.
            acceptLinkFragments = !station->tdls && !aggregate;
            if (acceptLinkFragments) {
                aggregate = station;
            }
            if (station->tdls) {
                return true;
            }
        } else if (station && id && *id < WifiLinks) {
            if (!aggregate) {
                aggregate = station;
                acceptLinkFragments = true;
            }
            if (acceptLinkFragments && !links[*id]) {
                links[*id] = station;
            }
        }
        return !acceptLinkFragments || wifiLinks(nestedLinks, [&](quint8 linkId, Bytes link) {
            return attributes(link, [&](int attr, Bytes value) {
                if (attr != NL80211_ATTR_STA_INFO) {
                    return true;
                }
                Station linkStation;
                if (!parseStation(value, linkStation)) {
                    return false;
                }
                if (!linkStation.tdls) {
                    links[linkId] = linkStation;
                }
                return true;
            });
        });
    }
};
}

std::unique_ptr<NetworkTransport> networkKernelTransport(int protocol)
{
    return std::make_unique<KernelTransport>(protocol);
}

struct NetworkCollector::State {
    SystemPaths paths;
    Channel route, generic;
    Clock clock;
    ReadModel readModel;
    ModelReader models;
    std::vector<AdapterFiles> adapters;
    std::optional<quint16> wifiFamily;
    Connection connection;

    AdapterFiles *find(int ifindex)
    {
        const auto found = std::ranges::find(adapters, ifindex, [](const AdapterFiles &entry) { return entry.adapter.ifindex; });
        return found == adapters.end() ? nullptr : &*found;
    }

    std::optional<quint16> resolveWifi()
    {
        if (wifiFamily) {
            return wifiFamily;
        }
        Request request;
        request.append(genlmsghdr{CTRL_CMD_GETFAMILY, 1, 0});
        constexpr char family[] = "nl80211";
        request.attr(CTRL_ATTR_FAMILY_NAME, family);
        std::optional<quint16> id;
        const bool success = generic.query(request, GENL_ID_CTRL, 0, [&] { id.reset(); }, [&](int type, Bytes data) {
            const auto header = read<genlmsghdr>(data);
            if (type != GENL_ID_CTRL || !header || header->cmd != CTRL_CMD_NEWFAMILY) {
                return false;
            }
            return attributes(data.subspan(sizeof(*header)), [&](int attr, Bytes value) {
                if (attr == CTRL_ATTR_FAMILY_ID) {
                    id = scalar<quint16>(value);
                }
                return true;
            });
        });
        if (success && id >= NLMSG_MIN_TYPE) {
            wifiFamily = id;
        }
        return wifiFamily;
    }

    State(const SystemPaths &paths, std::unique_ptr<NetworkTransport> route,
          std::unique_ptr<NetworkTransport> generic, Clock clock, ReadModel model)
        : paths(paths), route(transportOrKernel(std::move(route), NETLINK_ROUTE)),
          generic(transportOrKernel(std::move(generic), NETLINK_GENERIC)),
          clock(std::move(clock)), readModel(std::move(model))
    {
    }
};

NetworkCollector::NetworkCollector(const SystemPaths &paths, std::unique_ptr<NetworkTransport> route,
                                   std::unique_ptr<NetworkTransport> generic, Clock clock, ReadModel model)
    : m_state(std::make_unique<State>(paths, std::move(route), std::move(generic), std::move(clock), std::move(model)))
{
}

NetworkCollector::~NetworkCollector() = default;

std::optional<NetworkInventory> NetworkCollector::readInventory()
{
    auto &state = *m_state;
    const auto sys = QFileInfo(state.paths.path(u"sys"_s)).canonicalFilePath();
    NetworkInventory result;
    std::vector<Link> links;
    Request getLinks;
    getLinks.append(ifinfomsg{});
    // An inventory dump needs metadata only: never invoke dev_get_stats()
    // for all devices while discovering whether they are asleep.
    getLinks.attr(IFLA_EXT_MASK, quint32(RTEXT_FILTER_SKIP_STATS));
    if (!state.route.query(getLinks, RTM_GETLINK, NLM_F_DUMP, [&] { links.clear(); },
        [&](int type, Bytes data) {
            const auto link = type == RTM_NEWLINK ? parseLink(data) : std::nullopt;
            if (!link) {
                return false;
            }
            links.push_back(*link);
            return true;
        })) {
        return {};
    }
    for (const auto &link : links) {
        result.ignoredIfindexes.append(link.ifindex);
    }

    struct Candidate {
        QByteArray sortName;
        AdapterFiles files;
    };
    std::vector<Candidate> candidates;
    const QDir net(state.paths.path(u"sys/class/net"_s));
    const auto entries = net.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const auto virtualRoot = sys + u"/devices/virtual"_s;
    for (const auto &name : entries) {
        const auto path = net.filePath(name);
        const auto index = number<int>(sysfs(path + u"/ifindex"_s));
        if (!index) {
            continue;
        }
        const auto link = std::ranges::find(links, *index, &Link::ifindex);
        // ksystemstats v6.8.4 RtNetlinkBackend.cpp:213–225 also checks
        // ARPHRD_ETHER and excludes IFLA_INFO_KIND.
        if (link == links.end() || link->type != ARPHRD_ETHER || link->hasKind
            || number<int>(sysfs(path + u"/type"_s)) != ARPHRD_ETHER) {
            continue;
        }
        const auto device = QFileInfo(path + u"/device"_s).canonicalFilePath();
        if (device.isEmpty() || !device.startsWith(sys + u'/')
            || device == virtualRoot || device.startsWith(virtualRoot + u'/')) {
            continue;
        }
        const auto type = deviceType(path);
        if (type == DeviceType::Excluded) {
            continue;
        }

        AdapterFiles files;
        files.directory.reset(::open(QFile::encodeName(path).constData(), O_DIRECTORY | O_RDONLY | O_CLOEXEC));
        struct stat info{};
        if (files.directory.value < 0 || ::fstat(files.directory.value, &info) != 0) {
            continue;
        }
        openField(files.flags, files.directory.value, "flags");
        files.runtimeError = openField(files.runtime, files.directory.value, "device/power/runtime_status");
        auto &adapter = files.adapter;
        adapter.ifindex = link->ifindex;
        adapter.registration = info.st_ino;
        adapter.kind = (type == DeviceType::Wifi || QFileInfo::exists(path + u"/phy80211"_s)
                        || QFileInfo::exists(path + u"/wireless"_s)) ? NetworkKind::Wifi : NetworkKind::Ethernet;
        adapter.adminDown = files.adminDown();
        adapter.runtimeSuspended = files.suspended();
        const auto operstate = sysfs(path + u"/operstate"_s);
        // Linux operstates.rst:42–85. btop v1.4.8 btop_collect.cpp:2924
        // uses IFF_RUNNING; ksystemstats v6.8.4 RtNetlinkBackend.cpp:58
        // checks IF_OPER_UP. The kernel defines UNKNOWN as potentially usable.
        adapter.connected = !adapter.adminDown && number<int>(sysfs(path + u"/carrier"_s)) == 1
            && (operstate == "up" || (operstate == "unknown" && (link->flags & IFF_RUNNING)));
        if (adapter.connected && !adapter.runtimeSuspended && adapter.kind == NetworkKind::Ethernet) {
            // magpie a5272b3c stats.rs:28–33 reads the same sysfs field.
            // Interpret it as signed Mbit/s; disconnected values can be stale.
            const auto speed = number<int>(sysfs(path + u"/speed"_s));
            if (speed && *speed > 0) {
                adapter.speedMbps = speed;
            }
        }
        setModel(adapter, state.readModel ? state.readModel(path) : state.models.read(path, device, state.paths.root == u"/"_s));
        result.ignoredIfindexes.removeAll(adapter.ifindex);
        candidates.push_back({QFile::encodeName(name), std::move(files)});
    }

    std::ranges::sort(candidates, [](const Candidate &a, const Candidate &b) {
        return a.files.adapter.kind != b.files.adapter.kind
            ? a.files.adapter.kind < b.files.adapter.kind : naturalLess(a.sortName, b.sortName);
    });
    std::vector<AdapterFiles> adapters;
    adapters.reserve(candidates.size());
    for (const auto kind : {NetworkKind::Ethernet, NetworkKind::Wifi}) {
        const auto count = std::ranges::count(candidates, kind, [](const Candidate &a) { return a.files.adapter.kind; });
        int number = 0;
        for (auto &candidate : candidates) {
            auto &adapter = candidate.files.adapter;
            if (adapter.kind == kind) {
                adapter.labelNumber = ++number;
                if (count == 1) {
                    adapter.labelNumber = 0;
                }
                adapters.push_back(std::move(candidate.files));
            }
        }
    }
    for (const auto &entry : adapters) {
        result.adapters.append(entry.adapter);
    }

    if (!result.adapters.isEmpty()) {
        Request getAddresses;
        getAddresses.append(ifaddrmsg{});
        std::vector<std::pair<int, Address>> addresses;
        if (!state.route.query(getAddresses, RTM_GETADDR, NLM_F_DUMP, [&] { addresses.clear(); },
            [&](int type, Bytes data) {
                return type == RTM_NEWADDR && parseAddress(data, [&](int index, const Address &address) {
                    if (address.usable && std::ranges::find(result.adapters, index, &NetworkAdapter::ifindex) != result.adapters.end()) {
                        addresses.emplace_back(index, address);
                    }
                });
            })) {
            return {};
        }
        std::ranges::sort(addresses, [](const auto &a, const auto &b) {
            const auto key = [](const auto &pair) {
                const auto &[index, address] = pair;
                return std::tie(index, address.deprecated, address.kind, address.temporary, address.bytes);
            };
            return key(a) < key(b);
        });
        for (const auto &[index, address] : addresses) {
            auto adapter = std::ranges::find(result.adapters, index, &NetworkAdapter::ifindex);
            char text[INET6_ADDRSTRLEN];
            if (const auto printable = address.format(text)) {
                adapter->addresses.append({QString::fromLatin1(printable), address.kind, address.deprecated, address.temporary});
            }
        }

        for (const auto family : {AF_INET, AF_INET6}) {
            Request getRoutes;
            rtmsg route{};
            route.rtm_family = family;
            getRoutes.append(route);
            auto best = result.adapters.end();
            quint32 bestMetric = 0;
            if (!state.route.query(getRoutes, RTM_GETROUTE, NLM_F_DUMP, [&] { best = result.adapters.end(); },
                [&](int type, Bytes data) {
                    return type == RTM_NEWROUTE && parseDefaultRoute(data, family, [&](int index, quint32 metric) {
                        const auto found = std::ranges::find(result.adapters, index, &NetworkAdapter::ifindex);
                        if (found != result.adapters.end() && found->connected
                            && (best == result.adapters.end() || metric < bestMetric
                                || (metric == bestMetric && found < best))) {
                            best = found;
                            bestMetric = metric;
                        }
                    });
                })) {
                return {};
            }
            if (best != result.adapters.end()) {
                result.defaultIfindex = best->ifindex;
                break;
            }
        }
        if (!result.defaultIfindex) {
            const auto connected = std::ranges::find(result.adapters, true, &NetworkAdapter::connected);
            result.defaultIfindex = connected == result.adapters.end() ? result.adapters.front().ifindex : connected->ifindex;
        }
    }

    state.adapters = std::move(adapters);
    const auto *wifi = state.find(state.connection.ifindex);
    if (!wifi || !wifi->adapter.connected || wifi->adapter.registration != state.connection.registration) {
        state.connection = {};
    }
    return result;
}

NetworkCounterChange networkCounterChange(const NetworkCounters &previous, const NetworkCounters &current)
{
    if (previous.ifindex != current.ifindex || previous.registration != current.registration) {
        return NetworkCounterChange::Registration;
    }
    if (current.receiveBytes < previous.receiveBytes || current.transmitBytes < previous.transmitBytes) {
        return NetworkCounterChange::Rollback;
    }
    return NetworkCounterChange::Continuous;
}

std::optional<NetworkCounters> NetworkCollector::readCounters(int ifindex)
{
    auto &state = *m_state;
    const auto *entry = state.find(ifindex);
    if (!entry || entry->adminDown() || entry->suspended()) {
        return {};
    }
    Request request;
    ifinfomsg info{};
    info.ifi_index = ifindex;
    request.append(info);
    // magpie a5272b3c stats.rs:35–45 and btop v1.4.8
    // btop_collect.cpp:2962–2975 read two sysfs files. A single link query
    // retrieves the pair with one driver statistics call.
    std::optional<NetworkCounters> counters;
    if (!state.route.query(request, RTM_GETLINK, 0, [&] { counters.reset(); }, [&](int type, Bytes payload) {
        const auto link = read<ifinfomsg>(payload);
        if (type != RTM_NEWLINK || !link || link->ifi_index != ifindex) {
            return false;
        }
        return attributes(payload.subspan(sizeof(*link)), [&](int attr, Bytes data) {
            if (attr == IFLA_STATS64) {
                // rx_bytes and tx_bytes are in the common prefix of the
                // extensible rtnl_link_stats64, including older kernels.
                constexpr auto rx = offsetof(rtnl_link_stats64, rx_bytes);
                constexpr auto tx = offsetof(rtnl_link_stats64, tx_bytes);
                if (data.size() < tx + sizeof(quint64)) {
                    return false;
                }
                counters = NetworkCounters{ifindex, entry->adapter.registration,
                    *read<quint64>(data.subspan(rx)), *read<quint64>(data.subspan(tx)), {}};
            }
            return true;
        });
    })) {
        return {};
    }
    if (counters) {
        if (state.clock) {
            counters->sampledAt = state.clock();
        } else {
            timespec time{};
            if (::clock_gettime(CLOCK_BOOTTIME, &time) != 0) {
                return {};
            }
            counters->sampledAt = seconds(time.tv_sec) + nanoseconds(time.tv_nsec);
        }
    }
    return counters;
}

void NetworkCollector::readCounters(std::span<const int> ifindexes, std::span<std::optional<NetworkCounters>> output)
{
    Q_ASSERT(ifindexes.size() == output.size());
    for (size_t i = 0; i < std::min(ifindexes.size(), output.size()); ++i) {
        output[i] = readCounters(ifindexes[i]);
    }
}

std::optional<WifiDetails> NetworkCollector::readWifi(int ifindex)
{
    auto &state = *m_state;
    const auto *entry = state.find(ifindex);
    auto &previous = state.connection;
    if (previous.ifindex != ifindex) {
        previous = {};
    }
    if (!entry || !entry->adapter.connected || entry->adapter.kind != NetworkKind::Wifi
        || entry->adminDown() || entry->suspended()) {
        previous = {};
        return {};
    }

    const auto family = state.resolveWifi();
    if (!family) {
        return {};
    }
    Interface interface;
    if (!state.generic.query(wifiRequest(NL80211_CMD_GET_INTERFACE, ifindex), *family, 0, [&] { interface = {}; },
        [&](int type, Bytes payload) {
            return type == *family && visitWifi(payload, NL80211_CMD_NEW_INTERFACE, ifindex, [&](Bytes data) {
                Bytes ssid;
                const bool valid = attributes(data, [&](int attr, Bytes value) {
                    switch (attr) {
                    case NL80211_ATTR_IFTYPE:
                        interface.type = scalar<quint32>(value).value_or(NL80211_IFTYPE_UNSPECIFIED);
                        break;
                    case NL80211_ATTR_SSID:
                        ssid = value;
                        break;
                    case NL80211_ATTR_MLO_LINKS:
                        return wifiLinks(value, [&](quint8 id, Bytes data) {
                            auto &channel = interface.links[id].emplace();
                            return attributes(data, [&](int attr, Bytes value) {
                                channelAttr(channel, attr, value);
                                return true;
                            });
                        });
                    default:
                        channelAttr(interface.channel, attr, value);
                    }
                    return true;
                });
                if (valid && (interface.type == NL80211_IFTYPE_STATION || interface.type == NL80211_IFTYPE_P2P_CLIENT)) {
                    interface.nameSize = sanitizeNetworkName(ssid, interface.name);
                }
                return valid;
            });
        }) || (interface.type != NL80211_IFTYPE_STATION && interface.type != NL80211_IFTYPE_P2P_CLIENT)) {
        previous = {};
        return {};
    }

    WifiDetails details;
    details.m_name = interface.name;
    details.m_nameSize = interface.nameSize;
    const int mloLinks = int(std::ranges::count_if(interface.links, [](const auto &link) { return link.has_value(); }));
    auto stations = StationDump{};
    auto request = wifiRequest(NL80211_CMD_GET_STATION, ifindex);
    if (mloLinks > 1) {
        // A single dump includes fragments for every link on supporting
        // kernels. Plain dumps only give aggregate MLO station measurements.
        request.attr(StaDumpLinkStats, Bytes{});
    }
    const auto readStations = [&](const Request &request) {
        return state.generic.query(request, *family, NLM_F_DUMP, [&] { stations = {}; }, [&](int type, Bytes payload) {
            return type == *family && visitWifi(payload, NL80211_CMD_NEW_STATION, ifindex,
                                               [&](Bytes data) { return stations.add(data); });
        });
    };
    if (!readStations(request)) {
        stations = {};
    }

    const auto elapsed = stations.aggregate ? stations.aggregate->connectedSeconds : std::nullopt;
    const bool sameConnection = previous.ifindex == ifindex && previous.registration == entry->adapter.registration
        && QStringView(previous.name.data(), previous.nameSize) == details.networkName()
        && !(elapsed && previous.connectedSeconds && *elapsed < *previous.connectedSeconds);
    Connection connection;
    connection.ifindex = ifindex;
    connection.registration = entry->adapter.registration;
    connection.name = interface.name;
    connection.nameSize = interface.nameSize;
    connection.connectedSeconds = elapsed ? elapsed : sameConnection ? previous.connectedSeconds : std::nullopt;

    const WifiChannel *channel = nullptr;
    const Station *station = nullptr;
    if (mloLinks > 0) {
        details.linkCount = mloLinks;
        int chosen = -1;
        auto best = std::tuple{false, quint32(0), quint32(0)};
        for (size_t id = 0; id < interface.links.size(); ++id) {
            if (!interface.links[id]) {
                continue;
            }
            if (mloLinks == 1) {
                chosen = int(id);
            }
            if (const auto &link = stations.links[id]) {
                connection.traffic[id] = link->traffic;
                const auto rank = std::tuple{sameConnection && link->traffic.increasedFrom(previous.traffic[id]),
                    std::numeric_limits<quint32>::max() - link->inactiveMs.value_or(std::numeric_limits<quint32>::max()),
                    link->rx.kbps.value_or(0)};
                if (chosen < 0 || rank > best) {
                    chosen = int(id);
                    best = rank;
                }
            }
        }
        if (chosen >= 0) {
            details.linkId = quint8(chosen);
            channel = &*interface.links[chosen];
            if (stations.links[chosen]) {
                station = &*stations.links[chosen];
            } else if (mloLinks == 1 && stations.aggregate) {
                station = &*stations.aggregate;
            }
        }
    } else {
        details.linkCount = 1;
        channel = &interface.channel;
        if (stations.aggregate) {
            station = &*stations.aggregate;
        }
    }
    if (channel) {
        details.band = channel->band;
        details.widthMHz = channel->widthMHz;
    }
    if (station) {
        details.signalDbm = station->signal;
        details.signalBars = station->signal ? signalBars(*station->signal) : 0;
        details.receiveKbps = station->rx.kbps;
        details.transmitKbps = station->tx.kbps;
        const int generation = std::max(station->rx.generation, station->tx.generation);
        if (generation) {
            connection.generation = generation == 6 && details.band == WifiBand::GHz6
                ? WifiGeneration::Wifi6E : generation == 7 ? WifiGeneration::Wifi7
                : generation == 6 ? WifiGeneration::Wifi6 : generation == 5 ? WifiGeneration::Wifi5 : WifiGeneration::Wifi4;
        } else if (sameConnection && (station->rx.kbps || station->tx.kbps)) {
            connection.generation = previous.generation;
        }
        details.generation = connection.generation;
    }
    if (sameConnection && !connection.generation) {
        connection.generation = previous.generation;
    }
    previous = connection;
    return details;
}

struct NetworkWatcher::State {
    explicit State(std::unique_ptr<NetworkTransport> route)
        : channel(transportOrKernel(std::move(route), NETLINK_ROUTE))
    {
    }

    Channel channel;
};

NetworkWatcher::NetworkWatcher(std::unique_ptr<NetworkTransport> route)
    : m_state(std::make_unique<State>(std::move(route)))
{
}

NetworkWatcher::~NetworkWatcher() = default;

bool NetworkWatcher::open()
{
    return m_state->channel.socket->open(RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR
                                        | RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE);
}

void NetworkWatcher::close()
{
    m_state->channel.socket->close();
}

int NetworkWatcher::descriptor() const
{
    return m_state->channel.socket->descriptor();
}

bool NetworkWatcher::drain(const NetworkInventory &inventory)
{
    if (descriptor() < 0) {
        return false;
    }
    auto &channel = m_state->channel;
    const auto physical = [&](int index) { return std::ranges::find(inventory.adapters, index, &NetworkAdapter::ifindex); };
    bool changed = false;
    // Bound a single activation even if a producer is flooding the socket.
    // Unconsumed datagrams leave the descriptor readable for the next one.
    for (int datagram = 0; datagram < 64; ++datagram) {
        quint32 sender = 0;
        const int count = channel.socket->receive(channel.buffer, sender, 0ms);
        if (count == -EAGAIN || count == -ETIMEDOUT) {
            break;
        }
        if (count == -ENOBUFS || count == -EMSGSIZE) {
            changed = true;
            continue;
        }
        if (count <= 0 || size_t(count) > channel.buffer.size()) {
            return true;
        }
        const Channel::Datagram packet{std::span(channel.buffer).first(count)};
        if (sender != 0) {
            continue;
        }
        // Multicast events can carry the originating request's port and
        // sequence. The authenticated datagram sender above must be the kernel.
        const bool valid = walk(packet.bytes, &nlmsghdr::nlmsg_len, [&](const nlmsghdr &header, Bytes data) {
            switch (header.nlmsg_type) {
            case RTM_NEWLINK:
            case RTM_DELLINK:
                if (const auto link = parseLink(data)) {
                    // For a new hardware candidate, only the worker can
                    // resolve its sysfs device and DEVTYPE.
                    changed |= physical(link->ifindex) != inventory.adapters.end()
                        || (header.nlmsg_type == RTM_NEWLINK && link->type == ARPHRD_ETHER && !link->hasKind
                            && !inventory.ignoredIfindexes.contains(link->ifindex));
                    return true;
                }
                return false;
            case RTM_NEWADDR:
            case RTM_DELADDR:
                return parseAddress(data, [&](int index, const Address &address) {
                    const auto adapter = physical(index);
                    if (adapter == inventory.adapters.end()) {
                        return;
                    }
                    char text[INET6_ADDRSTRLEN];
                    if (!address.format(text)) {
                        return;
                    }
                    const auto old = std::ranges::find_if(adapter->addresses, [&](const NetworkAddress &entry) {
                        return entry.kind == address.kind && entry.text == QLatin1StringView(text);
                    });
                    if (old == adapter->addresses.end()) {
                        changed |= address.usable && header.nlmsg_type == RTM_NEWADDR;
                    } else {
                        changed |= header.nlmsg_type == RTM_DELADDR || !address.usable
                            || old->temporary != address.temporary || old->deprecated != address.deprecated;
                    }
                });
            case RTM_NEWROUTE:
            case RTM_DELROUTE:
                return parseDefaultRoute(data, AF_UNSPEC, [&](int index, quint32) {
                    changed |= physical(index) != inventory.adapters.end();
                });
            case NLMSG_OVERRUN:
            case NLMSG_ERROR:
                changed = true;
                break;
            }
            return true;
        });
        changed |= !valid;
    }
    return changed;
}
}
