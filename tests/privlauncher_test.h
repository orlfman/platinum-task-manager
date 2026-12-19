// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "preferences/privlauncher.h"

#include <optional>

namespace About::TestPriv
{
struct Config {
    std::optional<PrivEnvironment> env;
    QString fakePkexec;
    QString helperArg;
};

void setConfig(Config config);
void resetConfig();
}
