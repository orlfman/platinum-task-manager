// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "processes/appcontrol.h"

#include <QtTest>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

// Only this executable wraps sd-login. The window tests still use the host library.
// Session 71 is active, 85 is closing. Return malloc-owned data as sd-login does.
extern "C" int __wrap_sd_uid_get_sessions(uid_t uid, int requireActive, char ***ids)
{
    if (uid != getuid() || !ids)
        return -EINVAL;
    const int count = requireActive < 0 ? 2 : 1;
    auto **list = static_cast<char **>(std::calloc(count + 1, sizeof(char *)));
    Q_CHECK_PTR(list);
    list[0] = strdup("71");
    Q_CHECK_PTR(list[0]);
    if (count == 2) {
        list[1] = strdup("85");
        Q_CHECK_PTR(list[1]);
    }
    *ids = list;
    return count;
}

extern "C" int __wrap_sd_session_get_uid(const char *id, uid_t *uid)
{
    if (!id || (std::strcmp(id, "71") && std::strcmp(id, "85")))
        return -ENXIO;
    *uid = getuid();
    return 0;
}

extern "C" int __wrap_sd_session_get_type(const char *id, char **type)
{
    if (id && std::strcmp(id, "71") == 0)
        *type = strdup("wayland");
    else if (id && std::strcmp(id, "85") == 0)
        *type = strdup("x11");
    else
        return -ENXIO;
    Q_CHECK_PTR(*type);
    return 0;
}

class LoginSessionsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sessionList()
    {
        const auto sessions = About::systemLoginSessions();
        const auto ids = sessions.ids(getuid());
        QVERIFY(ids);
        QCOMPARE(*ids, (QByteArrayList{"71", "85"}));
        const auto active = sessions.session("71");
        const auto closing = sessions.session("85");
        QVERIFY(active);
        QVERIFY(closing);
        QCOMPARE(active->uid, getuid());
        QCOMPARE(closing->uid, getuid());
        QCOMPARE(active->type, "wayland");
        QCOMPARE(closing->type, "x11");
    }

    void countIncludesClosingSession()
    {
        const auto source = About::systemEndTaskSource(About::systemPaths());
        QVERIFY(source.graphicalSessions);
        QCOMPARE(source.graphicalSessions(), 2);
    }
};

QTEST_GUILESS_MAIN(LoginSessionsTest)
#include "loginsessions-test.moc"
