// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArrayList>
#include <QByteArrayView>

#include <functional>
#include <optional>

namespace About
{
struct LoginSession {
    uint uid;
    QByteArray type;
};

struct LoginSessions {
    using Lookup = std::function<std::optional<LoginSession>(QByteArrayView id)>;

    // An empty list means no sessions. A failed lookup gives std::nullopt.
    std::function<std::optional<QByteArrayList>(uint uid)> ids;
    Lookup session;
};

LoginSessions systemLoginSessions();
}
