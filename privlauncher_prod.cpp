// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privlauncher.h"

using namespace Qt::StringLiterals;

namespace About
{
PrivEnvironment defaultPrivEnvironment(const SystemPaths &)
{
    return {u"/"_s, QString::fromUtf8(PTM_HELPER_PATH), u"/usr/bin/pkexec"_s, 0, 0};
}

LaunchSpec privLaunchSpec(const Priv::Request &request)
{
    return buildLaunchSpec(u"/usr/bin/pkexec"_s, QString::fromUtf8(PTM_HELPER_PATH), request);
}
}
