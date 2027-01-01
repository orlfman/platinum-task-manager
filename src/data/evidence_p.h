// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>

#include <array>
#include <cerrno>
#include <functional>
#include <memory>
#include <optional>
#include <sys/stat.h>
#include <type_traits>

class QTemporaryFile;

namespace About
{
// Repeats a call that a signal interrupted. Not forever.
template<class Call> auto uninterrupted(Call call)
{
    auto result = call();
    for (int left = 100; left > 0 && errno == EINTR; --left) {
        if constexpr (std::is_pointer_v<decltype(result)>) {
            if (result)
                break;
        } else if (result >= 0) {
            break;
        }
        result = call();
    }
    return result;
}

// Files that decide which app a process belongs to. They can be on a drive that
// gives errors. Qt answers "not there" then, and a process could get the wrong
// app (#714). These functions give the same answer, but remember that it isn't
// known. Whoever asks looks at failed() at the end and uses nothing of it.
class Evidence
{
public:
    // Really not there, or not for us. Happens on every healthy computer.
    static bool absent(int error);
    void fail(const QByteArray &path);
    void check(int error, const QByteArray &path) { if (!absent(error)) fail(path); }
    bool failed() const { return m_failed; }
    QString file() const { return m_file; } // The first one.
    void clear() { m_failed = false; m_file.clear(); }

    // Before every single access that can wait for a drive. After a stall, or when
    // nobody wants the result any more, it says no: the answer couldn't be used, and
    // so the whole reading isn't known (#763).
    bool begin(const char *what, const QByteArray &path);

    std::optional<struct stat> look(const QByteArray &path); // Follows links.
    bool regular(const QString &path);
    bool executable(const QString &path);
    QString resolve(const QString &path); // Without any link, or empty.
    // Only regular files. Nothing else is ever opened for reading.
    std::optional<QByteArray> read(const QString &path, qsizetype most);
    // All of it. One that is larger isn't known, because its rest could matter (#728).
    std::optional<QByteArray> readAll(const QString &path, qsizetype most);
    // The same as read() for a descriptor from O_PATH, which stays open.
    std::optional<QByteArray> read(int file, const QByteArray &name, qsizetype most);
    // Every name in it, to the end.
    void list(const QByteArray &folder, const std::function<void(const QByteArray &name, unsigned char type)> &found);

private:
    class Access;
    bool m_failed = false;
    QString m_file;
};

// What a menu entry says. KConfig reads files itself and hides errors, so it never
// gets to see the real one. It parses a private copy of the text that Evidence has
// read. The same text gives the same answer without parsing it again.
struct EntryText {
    bool visible = false;
    QString name, icon, exec, startupClass;
};
class EntryParser
{
public:
    explicit EntryParser(QStringList desktops);
    ~EntryParser();
    // An error is one of the copy. The entry isn't known then either, and the
    // next time it's tried again.
    EntryText parse(const QByteArray &path, const QByteArray &text, Evidence &evidence);
    void closeCopy(); // At the end of each reading. It's made only when needed.
    void keep(const QMap<QString, QByteArray> &files); // Forgets all others, sometimes.

private:
    struct Known {
        std::array<size_t, 2> hashes;
        qsizetype size;
        EntryText entry;
    };
    const QStringList m_desktops;
    QHash<QByteArray, Known> m_known;
    std::unique_ptr<QTemporaryFile> m_copy;
};
}
