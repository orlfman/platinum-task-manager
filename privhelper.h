// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "privprotocol.h"

#include <dirent.h>
#include <functional>
#include <sys/stat.h>
#include <time.h>

namespace About::Priv
{
inline constexpr char ruleName[] = "90-platinum-task-manager-rapl.rules";
enum class RuleState { Unknown, Absent, Changed, Intact };
struct Inspection {
    bool rulesDirExists = false;
    RuleState state = RuleState::Unknown;
    std::optional<std::string> id;
    bool namesakesKnown = false;
    std::vector<std::string> namesakes; // Absolute paths, excluding our own rule.
};

// Read-only. rootfd is borrowed. Any Unknown or !namesakesKnown blocks both actions.
Inspection inspectPowerRule(int rootfd, uid_t uid = 0, gid_t gid = 0);

// All core I/O goes through this table. No launcher here. Production supplies
// the reload callback in helpermain.cpp, tests only ever supply a simulation.
struct Operations {
    Operations();
    std::function<int(int, const char *, int, uint64_t)> open2;
    std::function<int(int, const char *, int, mode_t)> create;
    std::function<int(int)> close;
    std::function<int(int, struct stat *)> stat;
    std::function<int(int, const char *, struct stat *, int)> lookup;
    std::function<ssize_t(int, const char *, char *, size_t)> readLink;
    std::function<ssize_t(int, void *, size_t)> read;
    std::function<ssize_t(int, const void *, size_t)> write;
    std::function<DIR *(int)> openDir;
    std::function<dirent *(DIR *)> next;
    std::function<int(DIR *)> closeDir;
    std::function<int(int, int)> lock;
    std::function<mode_t(mode_t)> mask;
    std::function<int(clockid_t, timespec *)> now;
    std::function<int(clockid_t, int, const timespec *, timespec *)> sleep;
    std::function<int(int, mode_t)> chmod;
    std::function<int(int)> sync;
    std::function<int(int, const char *, int, const char *, unsigned)> rename;
    std::function<int(int, const char *, int)> unlink;
    std::function<bool(int)> reload;
};

using Wait = std::function<pid_t(pid_t, int *, int)>;
bool waitForReload(pid_t child, const Wait &wait);

// rootfd is borrowed. The caller keeps lockfd open through process exit.
int runHelper(Operations &ops, int rootfd, uid_t uid, gid_t gid, const Request &request, int &lockfd);
}
