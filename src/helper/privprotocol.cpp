// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privprotocol.h"
#include "cpu/raplselect.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <sys/random.h>

namespace About::Priv
{
namespace
{
constexpr auto hex = "0123456789abcdef";
constexpr std::string_view header = "# Written by Platinum Task Manager. Do not edit.\n# id=";
constexpr std::string_view body =
    "\nSUBSYSTEM==\"powercap\", ACTION==\"add\", KERNEL==\"intel-rapl:*|intel-rapl-mmio:*\", "
    "KERNEL!=\"intel-rapl:*:*|intel-rapl-mmio:*:*\", ATTR{name}==\"package-*\", "
    "RUN+=\"/usr/bin/chmod a+r /sys%p/energy_uj\"\n";

bool validId(std::string_view s)
{
    return s.size() == 32 && s.find_first_not_of(hex) == s.npos;
}

bool validZone(const Zone &zone, std::optional<Rapl::Prefix> &prefix, std::span<const Zone> previous)
{
    const auto current = Rapl::prefixOf(zone.name);
    if (!current || (prefix && current != prefix) || zone.name.size() - zone.name.find(':') > 9
        || zone.inode == 0 || zone.mode > 0777)
        return false;
    prefix = current;
    return std::ranges::find(previous, zone.name, &Zone::name) == previous.end();
}

bool validRequest(const Request &request)
{
    if (!validId(request.nonce) || (request.ruleId && !validId(*request.ruleId)))
        return false;
    if (request.counters) {
        const auto &[live, previous] = *request.counters;
        if (!request.zones.empty())
            return false;
        if (request.action == Action::CountersOn)
            return !request.ruleId && !previous && live > 0;
        return request.action == Action::CountersOff && request.ruleId && previous && *previous > 0
            && (live == 0 || live == *previous);
    }
    if (request.action == Action::Off)
        return request.ruleId && request.zones.empty();
    if (request.action != Action::On || request.zones.empty() || request.zones.size() > maxZones)
        return false;
    std::optional<Rapl::Prefix> prefix;
    for (size_t i = 0; i < request.zones.size(); ++i)
        if (!validZone(request.zones[i], prefix, std::span(request.zones).first(i)))
            return false;
    return true;
}
}

std::optional<int32_t> parseCounterValue(std::string_view bytes)
{
    if (bytes.ends_with('\n'))
        bytes.remove_suffix(1);
    if (bytes.empty() || bytes.size() > 11 || bytes.starts_with("-0")
        || (bytes.size() > 1 && bytes.front() == '0'))
        return {};
    int32_t value;
    const auto end = bytes.data() + bytes.size();
    const auto [last, error] = std::from_chars(bytes.data(), end, value);
    if (last != end || error != std::errc())
        return {};
    return value;
}

namespace
{
constexpr std::string_view recordHeader = "# Written by Platinum Task Manager. Do not edit.\nid=";
constexpr std::string_view previousKey = "\nprevious=";
}

std::string recordText(const CounterRecord &record)
{
    if (!validId(record.id) || record.previous < 1)
        return {};
    return std::string(recordHeader).append(record.id).append(previousKey)
        .append(std::to_string(record.previous)) + '\n';
}

std::optional<CounterRecord> parseRecord(std::string_view bytes)
{
    if (!bytes.starts_with(recordHeader) || !bytes.ends_with('\n'))
        return {};
    bytes.remove_prefix(recordHeader.size());
    const auto id = bytes.substr(0, 32);
    if (!validId(id) || !bytes.substr(32).starts_with(previousKey))
        return {};
    const auto value = parseCounterValue(bytes.substr(32 + previousKey.size()));
    if (!value || *value <= 0)
        return {};
    return CounterRecord{std::string(id), *value};
}

std::vector<std::string> buildHelperArgs(const Request &request)
{
    if (!validRequest(request))
        return {};
    if (request.counters) {
        const auto &[live, previous] = *request.counters;
        if (previous)
            return {"1", "counters-off", request.nonce, "intact:" + *request.ruleId,
                    std::to_string(*previous), std::to_string(live)};
        return {"1", "counters-on", request.nonce, "absent", std::to_string(live)};
    }
    std::vector<std::string> args{"1", request.action == Action::On ? "rapl-on" : "rapl-off",
                                  request.nonce, request.ruleId ? "intact:" + *request.ruleId : "absent"};
    for (const auto &z : request.zones) {
        std::string mode(4, '0');
        for (int i = 0; i < 3; ++i)
            mode[3 - i] += (z.mode >> (3 * i)) & 7;
        args.push_back(z.name + "@" + std::to_string(z.inode) + "=" + mode);
    }
    return args;
}

std::optional<Request> parseHelperArgs(std::span<const std::string_view> args)
{
    if (args.size() < 4 || args.size() > 4 + maxZones || args[0] != "1"
        || !validId(args[2]))
        return {};
    Request request{args[1] == "rapl-on" ? Action::On : Action::Off, std::string(args[2]), {}, {}};
    if (args[3] != "absent") {
        if (!args[3].starts_with("intact:") || !validId(args[3].substr(7)))
            return {};
        request.ruleId = args[3].substr(7);
    }
    if (args[1] == "counters-on" || args[1] == "counters-off") {
        const bool off = args[1] == "counters-off";
        if (args.size() != (off ? 6u : 5u))
            return {};
        const auto decimal = [](std::string_view arg) {
            return arg.ends_with('\n') ? std::optional<int32_t>() : parseCounterValue(arg);
        };
        const auto live = decimal(args.back());
        if (!live)
            return {};
        request.action = off ? Action::CountersOff : Action::CountersOn;
        request.counters = CounterValues{*live, off ? decimal(args[4]) : std::nullopt};
        if (!validRequest(request))
            return {};
        return request;
    }
    if (args[1] != "rapl-on" && args[1] != "rapl-off")
        return {};
    for (auto arg : args.subspan(4)) {
        const auto at = arg.find('@');
        const auto eq = arg.find('=');
        if (arg.size() > 64 || at == arg.npos || eq == arg.npos || eq <= at + 1
            || arg[at + 1] == '0' || arg.size() != eq + 5)
            return {};
        Zone zone{std::string(arg.substr(0, at)), 0, 0};
        const auto end = arg.data() + eq;
        const auto [last, error] = std::from_chars(arg.data() + at + 1, end, zone.inode);
        if (last != end || error != std::errc())
            return {};
        for (auto c : arg.substr(eq + 1)) {
            if (c < '0' || c > '7')
                return {};
            zone.mode = zone.mode * 8 + (c - '0');
        }
        request.zones.push_back(std::move(zone));
    }
    if (!validRequest(request))
        return {};
    return request;
}

std::optional<std::string> generateNonce()
{
    std::array<unsigned char, 16> bytes;
    for (size_t used = 0; used < bytes.size();) {
        const auto n = getrandom(bytes.data() + used, bytes.size() - used, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return {};
        used += n;
    }
    std::string result;
    result.reserve(32);
    for (auto byte : bytes) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }
    return result;
}

std::string ruleText(std::string_view id)
{
    if (!validId(id))
        return {};
    return std::string(header).append(id).append(body);
}

std::optional<std::string> parseRule(std::string_view bytes)
{
    if (bytes.size() != header.size() + 32 + body.size() || !bytes.starts_with(header) || !bytes.ends_with(body))
        return {};
    const auto id = bytes.substr(header.size(), 32);
    return validId(id) ? std::optional(std::string(id)) : std::nullopt;
}

Outcome parseOutcome(bool normalExit, int code, std::string_view output, bool truncated, std::string_view nonce)
{
    if (!normalExit || truncated || output.size() > stdoutLimit || !validId(nonce))
        return Outcome::Uncertain;
    if (code == 126 && output.empty())
        return Outcome::Dismissed;
    if (code == 127 && output.empty())
        return Outcome::NotAuthorized;
    if (code == 4 && output == "PTM-PREFLIGHT\n")
        return Outcome::Preflight;
    if (code == 0 || code == 4 || code == 6) {
        const std::string id(nonce);
        if (output == "PTM-START " + id + "\nPTM-RESULT " + id + " " + std::to_string(code) + "\n")
            return code == 0 ? Outcome::Status0 : code == 4 ? Outcome::Status4 : Outcome::Status6;
    }
    return Outcome::Uncertain;
}
}
