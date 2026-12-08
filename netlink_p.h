// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "netdata.h"

#include <linux/netlink.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <utility>

namespace About::Detail::Netlink
{
using Bytes = std::span<const std::byte>;
using namespace std::chrono_literals;

inline constexpr size_t ReceiveSize = 32 * 1024;
inline constexpr size_t MaxDatagram = 4 * 1024 * 1024;

template <typename T>
std::optional<T> read(Bytes bytes)
{
    if (bytes.size() < sizeof(T)) {
        return {};
    }
    T value;
    std::memcpy(&value, bytes.data(), sizeof(T));
    return value;
}

template <typename T>
std::optional<T> scalar(Bytes bytes)
{
    return bytes.size() == sizeof(T) ? read<T>(bytes) : std::nullopt;
}

template <typename Header, typename Visit>
bool walk(Bytes bytes, auto Header::*size, Visit visit)
{
    while (!bytes.empty()) {
        const auto header = read<Header>(bytes);
        if (!header) {
            return false;
        }
        const size_t length = (*header).*size;
        if (length < sizeof(Header) || length > bytes.size()) {
            return false;
        }
        const size_t padding = (4 - length % 4) % 4;
        if (padding > bytes.size() - length) {
            return false;
        }
        if (!visit(*header, bytes.subspan(sizeof(Header), length - sizeof(Header)))) {
            return false;
        }
        bytes = bytes.subspan(length + padding);
    }
    return true;
}

template <typename Visit>
bool attributes(Bytes bytes, Visit visit)
{
    return walk(bytes, &nlattr::nla_len, [&](const nlattr &attr, Bytes value) {
        return visit(attr.nla_type & NLA_TYPE_MASK, value);
    });
}

// Fixed-size outgoing messages. All requests in the collector are small.
struct Request {
    std::array<std::byte, 128> bytes{};
    size_t used = NLMSG_HDRLEN;

    void append(Bytes data)
    {
        Q_ASSERT(NLA_ALIGN(data.size()) <= bytes.size() - used);
        if (!data.empty()) {
            std::memcpy(bytes.data() + used, data.data(), data.size());
        }
        used += NLA_ALIGN(data.size());
    }

    template <typename T>
    void append(const T &value)
    {
        append(std::as_bytes(std::span{&value, 1}));
    }

    void attr(quint16 type, Bytes data)
    {
        const nlattr header{quint16(NLA_HDRLEN + data.size()), type};
        append(header);
        append(data);
    }

    template <typename T>
    void attr(quint16 type, const T &value)
    {
        attr(type, std::as_bytes(std::span{&value, 1}));
    }

    Bytes message(quint16 type, quint16 flags, quint32 seq, quint32 port)
    {
        const nlmsghdr header{quint32(used), type, quint16(NLM_F_REQUEST | flags), seq, port};
        std::memcpy(bytes.data(), &header, sizeof(header));
        return Bytes(bytes).first(used);
    }
};

class Channel
{
public:
    explicit Channel(std::unique_ptr<NetworkTransport> transport)
        : socket(std::move(transport)), buffer(ReceiveSize)
    {
    }

    template <typename Reset, typename Visit>
    bool query(Request request, quint16 type, quint16 flags, Reset reset, Visit visit)
    {
        for (int attempt = 0; attempt < 3; ++attempt) {
            reset();
            const int error = exchange(request, type, flags, visit);
            if (error != -EINTR) {
                return error == 0;
            }
        }
        return false;
    }

    std::unique_ptr<NetworkTransport> socket;
    std::vector<std::byte> buffer;

    // Keep the receive workspace reusable without retaining attributes we skip.
    struct Datagram {
        std::span<std::byte> bytes;
        ~Datagram() { explicit_bzero(bytes.data(), bytes.size()); }
    };

private:
    template <typename Visit>
    int exchange(Request &request, quint16 type, quint16 flags, Visit visit)
    {
        if (!socket->open(0)) {
            return -EIO;
        }
        if (++m_seq == 0) {
            ++m_seq;
        }
        if (!socket->send(request.message(type, flags, m_seq, socket->port()))) {
            socket->close();
            return -EIO;
        }

        constexpr auto waitLimit = 100ms;
        const auto deadline = std::chrono::steady_clock::now() + waitLimit;
        bool multi = (flags & NLM_F_DUMP) != 0;
        bool interrupted = false;
        bool invalid = false;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            quint32 sender = 0;
            const int count = socket->receive(buffer, sender, std::max(0ms, remaining));
            if (count <= 0 || size_t(count) > buffer.size()) {
                socket->close();
                return count < 0 ? count : -EIO;
            }
            const Datagram packet{std::span(buffer).first(count)};
            if (sender != 0) {
                continue;
            }

            bool done = false;
            bool sawReply = false;
            int status = 0;
            if (!walk(packet.bytes, &nlmsghdr::nlmsg_len, [&](const nlmsghdr &header, Bytes payload) {
                if (header.nlmsg_seq != m_seq || header.nlmsg_pid != socket->port()) {
                    return true;
                }
                if (done || header.nlmsg_type == NLMSG_NOOP) {
                    return true;
                }
                multi |= (header.nlmsg_flags & NLM_F_MULTI) != 0;
                interrupted |= (header.nlmsg_flags & NLM_F_DUMP_INTR) != 0;
                switch (header.nlmsg_type) {
                case NLMSG_ERROR: {
                    const auto error = read<nlmsgerr>(payload);
                    status = error && error->error <= 0 ? error->error : -EBADMSG;
                    done = status != 0 || !multi;
                    break;
                }
                case NLMSG_DONE: {
                    const auto error = read<int>(payload);
                    status = error && *error <= 0 ? *error : payload.empty() ? 0 : -EBADMSG;
                    done = true;
                    break;
                }
                case NLMSG_OVERRUN:
                    status = -ENOBUFS;
                    done = true;
                    break;
                default:
                    sawReply = true;
                    if (!invalid && !interrupted) {
                        invalid = !visit(header.nlmsg_type, payload);
                    }
                }
                return true;
            })) {
                socket->close();
                return -EBADMSG;
            }
            if (done || (sawReply && !multi)) {
                if (status != 0) {
                    return status;
                }
                if (interrupted) {
                    return -EINTR;
                }
                return invalid ? -EBADMSG : 0;
            }
        }
        socket->close();
        return -ETIMEDOUT;
    }

    quint32 m_seq = 0;
};
}
