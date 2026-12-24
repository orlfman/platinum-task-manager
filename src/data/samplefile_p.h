// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFile>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fcntl.h>
#include <optional>
#include <string_view>
#include <type_traits>
#include <unistd.h>
#include <utility>

namespace About::Detail
{
template <typename T>
std::optional<T> number(QByteArrayView bytes)
{
    bytes = bytes.trimmed();
    if (bytes.isEmpty()) {
        return std::nullopt;
    }
    T value{};
    const auto [last, error] = std::from_chars(bytes.begin(), bytes.end(), value);
    return error == std::errc() && last == bytes.end() ? std::optional(value) : std::nullopt;
}

// Tells one program from the next in the same process. Field 28 of
// /proc/<pid>/stat, startstack, moves with every exec and is 0 once the process
// hides. rest starts right after an earlier field, ahead fields before it.
inline size_t programHash(size_t nameHash, std::string_view rest, int ahead)
{
    size_t at = 0;
    while (--ahead > 0) {
        at = rest.find(' ', at + 1);
        if (at == rest.npos) {
            return nameHash;
        }
    }
    const auto field = rest.substr(std::min(at + 1, rest.size()));
    const auto stack = field.substr(0, field.find_first_of(" \n"));
    return stack.empty() ? nameHash : qHash(QByteArrayView(stack.data(), qsizetype(stack.size())), nameHash);
}

struct Fd {
    int value = -1;
    Fd() noexcept = default;
    explicit Fd(int newValue) noexcept : value(newValue) {}
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    Fd(Fd &&other) noexcept : value(std::exchange(other.value, -1)) {}
    Fd &operator=(Fd &&other) noexcept
    {
        reset(std::exchange(other.value, -1));
        return *this;
    }
    ~Fd() { reset(); }
    void reset(int newValue = -1) noexcept
    {
        if (newValue == value) {
            return;
        }
        if (value >= 0) {
            ::close(value);
        }
        value = newValue;
    }
};

static_assert(!std::is_copy_constructible_v<Fd>);
static_assert(!std::is_copy_assignable_v<Fd>);
static_assert(std::is_nothrow_move_constructible_v<Fd>);
static_assert(std::is_nothrow_move_assignable_v<Fd>);
static_assert(!std::is_convertible_v<int, Fd>);

struct SampleFile {
    QByteArray path;
    Fd fd;
    bool blocked = false; // The caller decides when to retry an unavailable file.

    explicit SampleFile(const QString &filePath) : path(QFile::encodeName(filePath)) {}

    ssize_t read(char *buffer, size_t size, bool keepOpen)
    {
        Fd temporary;
        auto &handle = keepOpen ? fd : temporary;
        if (handle.value < 0) {
            int opened;
            do {
                opened = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
            } while (opened < 0 && errno == EINTR);
            if (opened < 0) {
                return -errno;
            }
            handle.reset(opened);
        }
        ssize_t n;
        do {
            n = ::pread(handle.value, buffer, size, 0);
        } while (n < 0 && errno == EINTR);
        return n < 0 ? -errno : n;
    }

    template <typename T>
    std::optional<T> readSensor(bool keepOpen, int *transient = nullptr)
    {
        if (blocked) {
            return std::nullopt;
        }
        char bytes[64];
        const auto n = read(bytes, sizeof(bytes), keepOpen);
        if (n > 0 && n < ssize_t(sizeof(bytes))) {
            if (const auto value = number<T>(QByteArrayView(bytes, n))) {
                return value;
            }
        }
        fd.reset();
        if (transient && (n == -EMFILE || n == -ENFILE || n == -ENOMEM))
            *transient = int(-n);
        else
            blocked = true;
        return std::nullopt;
    }
};

inline std::optional<quint64> parseKibLine(QByteArrayView line, QByteArrayView key)
{
    if (line.size() <= key.size() || !line.startsWith(key) || line[key.size()] != ':') {
        return std::nullopt;
    }
    const auto isSpace = [](char ch) { return ch == ' ' || ch == '\t' || ch == '\r'; };
    qsizetype pos = key.size() + 1;
    while (pos < line.size() && isSpace(line[pos])) {
        ++pos;
    }
    const qsizetype numStart = pos;
    while (pos < line.size() && line[pos] >= '0' && line[pos] <= '9') {
        ++pos;
    }
    if (pos == numStart) {
        return std::nullopt;
    }
    const auto numView = line.sliced(numStart, pos - numStart);
    const qsizetype unitSpaceStart = pos;
    while (pos < line.size() && isSpace(line[pos])) {
        ++pos;
    }
    if (pos == unitSpaceStart || line.size() - pos < 2 || line.sliced(pos, 2) != "kB") {
        return std::nullopt;
    }
    pos += 2;
    while (pos < line.size() && isSpace(line[pos])) {
        ++pos;
    }
    if (pos != line.size()) {
        return std::nullopt;
    }
    bool ok = false;
    const auto value = numView.toULongLong(&ok);
    return ok ? std::optional(value) : std::nullopt;
}
}
