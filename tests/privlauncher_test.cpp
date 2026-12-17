// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privlauncher_test.h"

#include <unistd.h>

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

LaunchSpec privLaunchSpec(const Priv::Request &request)
{
    return buildLaunchSpec(g_config.fakePkexec, g_config.helperArg, request);
}
}
