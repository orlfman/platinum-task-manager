// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "raplselect.h"

#include <algorithm>
#include <charconv>

namespace About::Rapl
{
std::optional<Prefix> prefixOf(std::string_view name)
{
    const auto split = name.find(':');
    if (split == name.npos || split + 1 == name.size()
        || name.find_first_not_of("0123456789abcdef", split + 1) != name.npos)
        return {};
    const auto prefix = name.substr(0, split);
    if (prefix == "intel-rapl")
        return Prefix::Primary;
    if (prefix == "intel-rapl-mmio")
        return Prefix::Mmio;
    return {};
}

static std::optional<unsigned> number(std::string_view s)
{
    constexpr auto space = " \t\r\n\v\f";
    const auto start = s.find_first_not_of(space);
    if (start == s.npos)
        return {};
    unsigned value;
    const auto end = s.data() + s.find_last_not_of(space) + 1;
    const auto [last, error] = std::from_chars(s.data() + start, end, value);
    return error == std::errc() && last == end ? std::optional(value) : std::nullopt;
}

std::optional<Package> packageOf(std::string_view label)
{
    if (!label.starts_with("package-"))
        return {};
    label.remove_prefix(8);
    const auto split = label.find("-die-");
    const auto package = number(label.substr(0, split));
    if (!package)
        return {};
    if (split == label.npos)
        return Package{*package, {}};
    if (const auto die = number(label.substr(split + 5)))
        return Package{*package, die};
    return {};
}

Selection select(std::span<const Zone> zones)
{
    Selection result;
    for (const auto prefix : order) {
        for (size_t i = 0; i < zones.size(); ++i) {
            const auto &[name, label] = zones[i];
            if (prefixOf(name) != prefix || (!label.empty() && !label.starts_with("package-")))
                continue;
            const auto key = packageOf(label);
            if (!key || std::ranges::find(result.packages, *key) != result.packages.end())
                return {State::IncompleteZones, {}, {}};
            result.packages.push_back(*key);
            result.indices.push_back(i);
        }
        if (!result.indices.empty()) {
            result.state = State::Selected;
            break;
        }
    }
    return result;
}

bool Selection::covers(std::span<const Cpu> cpus) const
{
    // An entirely offline package can lose its zone. Unknown online state
    // still requires coverage of a known package.
    for (const auto &cpu : cpus) {
        if (cpu.online != false && cpu.package && *cpu.package >= 0
            && std::ranges::find(packages, unsigned(*cpu.package), &Package::number) == packages.end())
            return false;
    }
    return true;
}
}
