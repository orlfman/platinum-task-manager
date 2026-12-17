// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privlauncher.h"

#include <QCoreApplication>

#include <cerrno>
#include <fcntl.h>
#include <linux/openat2.h>
#include <string>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

namespace About
{
namespace
{
constexpr int dirFlags = O_RDONLY | O_CLOEXEC | O_DIRECTORY;

struct ScopedFd {
    int fd = -1;
    explicit ScopedFd(int value = -1) : fd(value) {}
    ~ScopedFd()
    {
        if (fd >= 0)
            ::close(fd);
    }
    ScopedFd(const ScopedFd &) = delete;
    ScopedFd &operator=(const ScopedFd &) = delete;
    ScopedFd(ScopedFd &&other) noexcept : fd(other.fd) { other.fd = -1; }
    ScopedFd &operator=(ScopedFd &&other) noexcept
    {
        if (this != &other) {
            if (fd >= 0)
                ::close(fd);
            fd = other.fd;
            other.fd = -1;
        }
        return *this;
    }
    explicit operator bool() const { return fd >= 0; }
};

int openNoSymlinks(int dirfd, const char *name, int flags)
{
    const open_how how{static_cast<uint64_t>(flags), 0, RESOLVE_NO_SYMLINKS};
    return static_cast<int>(::syscall(SYS_openat2, dirfd, name, &how, sizeof(how)));
}

bool splitAbsolute(std::string_view path, std::vector<std::string> &parts)
{
    if (path.size() < 2 || path.front() != '/' || path.back() == '/')
        return false;
    path.remove_prefix(1);
    while (!path.empty()) {
        const auto slash = path.find('/');
        const auto part = path.substr(0, slash);
        if (part.empty() || part == "." || part == "..")
            return false;
        parts.emplace_back(part);
        if (slash == std::string_view::npos)
            break;
        path.remove_prefix(slash + 1);
    }
    return !parts.empty();
}

bool safeParentDir(int fd, uid_t uid)
{
    struct stat st{};
    return ::fstat(fd, &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == uid && !(st.st_mode & 0022);
}

enum class TargetStatus { Ok, Missing, Unsafe };

TargetStatus inspectExecutable(int rootfd, std::string_view path, uid_t uid, gid_t gid,
                               bool checkGroup, mode_t expectedMode)
{
    std::vector<std::string> parts;
    if (!splitAbsolute(path, parts) || !safeParentDir(rootfd, uid))
        return TargetStatus::Unsafe;

    ScopedFd current;
    auto openDirStep = [&](int base, const std::string &name) -> TargetStatus {
        ScopedFd next(openNoSymlinks(base, name.c_str(), dirFlags));
        if (!next)
            return errno == ENOENT ? TargetStatus::Missing : TargetStatus::Unsafe;
        if (!safeParentDir(next.fd, uid))
            return TargetStatus::Unsafe;
        current = std::move(next);
        return TargetStatus::Ok;
    };

    size_t index = 0;
    if (parts.size() > 1 && (parts[0] == "lib" || parts[0] == "bin" || parts[0] == "sbin")) {
        struct stat st{};
        if (::fstatat(rootfd, parts[0].c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0)
            return errno == ENOENT ? TargetStatus::Missing : TargetStatus::Unsafe;
        if (S_ISLNK(st.st_mode)) {
            const std::string expected = "usr/" + parts[0];
            char target[16];
            const ssize_t len = ::readlinkat(rootfd, parts[0].c_str(), target, sizeof(target));
            if (st.st_uid != uid || (checkGroup && st.st_gid != gid)
                || len != static_cast<ssize_t>(expected.size())
                || std::string_view(target, static_cast<size_t>(len)) != expected)
                return TargetStatus::Unsafe;
            if (const auto r = openDirStep(rootfd, "usr"); r != TargetStatus::Ok)
                return r;
            if (const auto r = openDirStep(current.fd, parts[0]); r != TargetStatus::Ok)
                return r;
            index = 1;
        }
    }

    for (; index + 1 < parts.size(); ++index) {
        if (const auto r = openDirStep(current ? current.fd : rootfd, parts[index]); r != TargetStatus::Ok)
            return r;
    }

    const int parent = current ? current.fd : rootfd;
    const auto &leaf = parts.back();
    struct stat st{};
    if (::fstatat(parent, leaf.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return errno == ENOENT ? TargetStatus::Missing : TargetStatus::Unsafe;
    if (!S_ISREG(st.st_mode) || st.st_uid != uid || (checkGroup && st.st_gid != gid)
        || (st.st_mode & 07777) != expectedMode)
        return TargetStatus::Unsafe;
    return TargetStatus::Ok;
}
}

HelperCheck checkInstalledHelper(int rootfd, std::string_view helperPath, std::string_view pkexecPath,
                                 uid_t uid, gid_t gid)
{
    if (rootfd < 0)
        return {false, QCoreApplication::translate("Preferences", "Could not check the installed helper.")};
    switch (inspectExecutable(rootfd, helperPath, uid, gid, /*checkGroup=*/true, 0755)) {
    case TargetStatus::Missing:
        return {false, QCoreApplication::translate("Preferences",
            "The system helper is not installed. See the README for system-wide installation.")};
    case TargetStatus::Unsafe:
        return {false, QCoreApplication::translate("Preferences",
            "The system helper is not installed safely (it must be root:root 0755 in root-owned directories). "
            "See the README for system-wide installation.")};
    case TargetStatus::Ok:
        break;
    }
    switch (inspectExecutable(rootfd, pkexecPath, uid, gid, /*checkGroup=*/false, 04755)) {
    case TargetStatus::Missing:
        return {false, QCoreApplication::translate("Preferences",
            "pkexec is not installed, so this app cannot ask for administrator permission.")};
    case TargetStatus::Unsafe:
        return {false, QCoreApplication::translate("Preferences",
            "pkexec is not installed safely, so this app cannot ask for administrator permission.")};
    case TargetStatus::Ok:
        break;
    }
    return {true, {}};
}

LaunchSpec buildLaunchSpec(const QString &pkexecPath, const QString &helperPath, const Priv::Request &request)
{
    if (pkexecPath.isEmpty() || helperPath.isEmpty())
        return {};
    const auto args = Priv::buildHelperArgs(request);
    if (args.empty())
        return {};
    QStringList list;
    list.reserve(static_cast<qsizetype>(args.size()) + 2);
    list.append(QStringLiteral("--disable-internal-agent"));
    list.append(helperPath);
    for (const auto &arg : args)
        list.append(QString::fromUtf8(arg.data(), static_cast<qsizetype>(arg.size())));
    return {pkexecPath, std::move(list)};
}
}
