// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "helper/privprotocol.h"
#include "data/systemdata.h"

#include <QString>
#include <QStringList>

#include <string_view>
#include <sys/types.h>

namespace About
{
struct HelperCheck {
    bool ok = false;
    QString reason;
};

struct PrivEnvironment {
    QString root;
    QString helperPath;
    QString pkexecPath;
    uid_t uid = 0;
    gid_t gid = 0;
};

namespace Priv { struct CounterInspection; }
// Only the test launcher substitutes the procfs magic for a fixture.
Priv::CounterInspection inspectCounterPolicy(int rootfd, const PrivEnvironment &env);

struct LaunchSpec {
    QString program;
    QStringList arguments;
    bool valid() const { return !program.isEmpty(); }
};

// Worker-safe path and metadata verification for the installed helper and pkexec.
// rootfd is borrowed.
HelperCheck checkInstalledHelper(int rootfd, std::string_view helperPath, std::string_view pkexecPath,
                                 uid_t uid = 0, gid_t gid = 0);

// Shared pure outer-argv builder used by both production and test launcher units.
LaunchSpec buildLaunchSpec(const QString &pkexecPath, const QString &helperPath, const Priv::Request &request);

// Production and test builds link different translation units for these two
// functions so test binaries never embed production pkexec or helper paths.
PrivEnvironment defaultPrivEnvironment(const SystemPaths &paths);
LaunchSpec privLaunchSpec(const Priv::Request &request);
}
