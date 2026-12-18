// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace About::Priv
{
enum class Action { On, Off, CountersOn, CountersOff };

struct CounterValues {
    int32_t live;
    std::optional<int32_t> previous; // Only for Turn Off.
    bool operator==(const CounterValues &) const = default;
};

struct CounterRecord {
    std::string id;
    int32_t previous;
    bool operator==(const CounterRecord &) const = default;
};
std::optional<int32_t> parseCounterValue(std::string_view bytes);
std::string recordText(const CounterRecord &record);
std::optional<CounterRecord> parseRecord(std::string_view bytes);

struct Zone {
    std::string name;
    uint64_t inode;
    unsigned mode;
    bool operator==(const Zone &) const = default;
};
struct Request {
    Action action;
    std::string nonce;
    std::optional<std::string> ruleId; // nullopt means expect absent.
    std::vector<Zone> zones;
    std::optional<CounterValues> counters{};
    bool operator==(const Request &) const = default;
};

inline constexpr size_t maxZones = 64;
inline constexpr size_t stdoutLimit = 1024;
inline constexpr size_t stderrLimit = 65536;

// Arguments exclude the executable path. Empty vector means invalid input.
std::vector<std::string> buildHelperArgs(const Request &request);
std::optional<Request> parseHelperArgs(std::span<const std::string_view> args);
std::optional<std::string> generateNonce();
std::string ruleText(std::string_view id);
std::optional<std::string> parseRule(std::string_view bytes);

enum class Outcome { Dismissed, NotAuthorized, Preflight, Status0, Status4, Status6, Uncertain };
// truncated covers either output stream.
Outcome parseOutcome(bool normalExit, int code, std::string_view output, bool truncated, std::string_view nonce);
}
