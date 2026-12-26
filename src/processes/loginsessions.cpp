// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "loginsessions.h"

#include <systemd/sd-login.h>

#include <cstdlib>
#include <memory>

namespace About
{
namespace
{
struct FreeIds {
    void operator()(char **ids) const
    {
        for (char **id = ids; *id; ++id)
            std::free(*id);
        std::free(ids);
    }
};

std::optional<QByteArrayList> sessionIds(uint uid)
{
    char **ids = nullptr;
    // Include closing sessions. An extra graphical session can only block an action.
    const int count = sd_uid_get_sessions(uid, -1, &ids);
    const std::unique_ptr<char *, FreeIds> owner(ids);
    if (count < 0)
        return {};

    QByteArrayList result;
    result.reserve(count);
    for (int i = 0; i < count; ++i)
        result.append(QByteArray(ids[i]));
    return result;
}

std::optional<LoginSession> loginSession(QByteArrayView id)
{
    // A null pointer selects our own session. A scope's ID ends just before ".scope".
    if (id.isEmpty() || id.contains('\0'))
        return {};
    const QByteArray name = id.toByteArray();
    uid_t uid;
    if (sd_session_get_uid(name.constData(), &uid) < 0)
        return {};
    char *type = nullptr;
    const int status = sd_session_get_type(name.constData(), &type);
    const std::unique_ptr<char, decltype(&std::free)> owner(type, std::free);
    if (status < 0 || !type)
        return {};
    return LoginSession{uid, QByteArray(type)};
}
}

LoginSessions systemLoginSessions()
{
    return {sessionIds, loginSession};
}
}
