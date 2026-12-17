// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace About::Rapl
{
enum class Prefix { Primary, Mmio };
inline constexpr Prefix order[] = {Prefix::Primary, Prefix::Mmio};
std::optional<Prefix> prefixOf(std::string_view name);

struct Zone {
    std::string name;
    std::string label; // Empty if unreadable.
};
struct Cpu {
    std::optional<bool> online;
    std::optional<int> package;
};
struct Package {
    unsigned number;
    std::optional<unsigned> die;
    bool operator==(const Package &) const = default;
};
std::optional<Package> packageOf(std::string_view label);

enum class State { Empty, IncompleteZones, Selected };
struct Selection {
    State state = State::Empty;
    std::vector<size_t> indices;
    std::vector<Package> packages;
    bool covers(std::span<const Cpu> cpus) const;
};

// Readers may defer MMIO entirely until the primary selection is Empty.
// IncompleteZones always stops the search. Coverage needs only online CPUs.
Selection select(std::span<const Zone> zones);
}
