// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privlauncher.h"

#include "helper/privhelper.h"

using namespace Qt::StringLiterals;

namespace About
{
PrivEnvironment defaultPrivEnvironment(const SystemPaths &)
{
    return {u"/"_s, QString::fromUtf8(PTM_HELPER_PATH), u"/usr/bin/pkexec"_s, 0, 0};
}

Priv::CounterInspection inspectCounterPolicy(int rootfd, const PrivEnvironment &env)
{
    return Priv::inspectCounters(rootfd, env.uid, env.gid);
}

LaunchSpec privLaunchSpec(const Priv::Request &request)
{
    return buildLaunchSpec(u"/usr/bin/pkexec"_s, QString::fromUtf8(PTM_HELPER_PATH), request);
}
}
