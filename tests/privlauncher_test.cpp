// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privlauncher_test.h"

#include <unistd.h>

#include "helper/privhelper.h"
#include <linux/magic.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
TestPriv::Config g_config;
}

namespace TestPriv
{
void setConfig(Config config)
{
    g_config = std::move(config);
}

void resetConfig()
{
    g_config = {};
}
}

PrivEnvironment defaultPrivEnvironment(const SystemPaths &paths)
{
    if (g_config.env)
        return *g_config.env;
    if (!paths.root.isEmpty())
        return {paths.root, u"/fixture/helper"_s, u"/fixture/pkexec"_s, ::geteuid(), ::getegid()};
    return {};
}

Priv::CounterInspection inspectCounterPolicy(int rootfd, const PrivEnvironment &env)
{
    Priv::Operations ops;
    if (env.root != u"/")
        ops.statfs = [](int, struct statfs *fs) { fs->f_type = PROC_SUPER_MAGIC; return 0; };
    return Priv::inspectCounters(ops, rootfd, env.uid, env.gid);
}

LaunchSpec privLaunchSpec(const Priv::Request &request)
{
    return buildLaunchSpec(g_config.fakePkexec, g_config.helperArg, request);
}
}
