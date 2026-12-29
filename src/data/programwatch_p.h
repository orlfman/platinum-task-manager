// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "evidence_p.h"

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>
#include <vector>

namespace About
{
// The files that decide which program a menu entry starts: start scripts, the
// links on the way, and the folders of PATH that come before (#651). None of
// them changes the entry itself. The kernel reports changes, so an update that
// finds nothing costs one read.
class ProgramWatch
{
public:
    // Errors on the way go to evidence, which has to live longer.
    explicit ProgramWatch(Evidence *evidence = nullptr) : m_evidence(evidence ? evidence : &m_own) {}
    ~ProgramWatch();
    ProgramWatch(const ProgramWatch &) = delete;
    ProgramWatch &operator=(const ProgramWatch &) = delete;

    // Call before looking at a file, so that no change falls in between.
    // Remembers every name on the way to it, also of links and what is missing.
    // Returns where it leads (/ is empty), or nothing if something is missing.
    std::optional<QByteArray> follow(const QString &path, const QString &id);
    // The same for every place where PATH could find a program. Returns the
    // first one, as QStandardPaths::findExecutable() does.
    QString search(const QString &program, const QString &id);
    void forget(const QString &id);
    // Whose files may have changed since the last call. An empty ID means
    // everyone's, and that a new watch has to be made. Not every filesystem
    // reports changes. With look, the files are compared as well.
    QSet<QString> changed(bool look = false);

private:
    struct Stamp {
        quint64 device, inode;
        qint64 size, seconds, nanoseconds;
        quint32 mode;
        bool operator==(const Stamp &) const = default;
    };
    struct Name {
        QByteArray name;
        std::optional<Stamp> stamp;
        QList<QString> ids;
        bool shared = false; // A folder on the way to other names here.
    };
    struct Folder {
        QByteArray path;
        int watch = -1;
        std::vector<Name> names; // Sorted. Most folders have one or two.
    };
    void report(const Name &name);
    std::optional<Stamp> stamp(const QByteArray &path);
    std::optional<Stamp> remember(const QByteArray &folder, const QByteArray &name, const QString &id, bool last);
    Evidence m_own;
    Evidence *m_evidence;
    int m_fd = -1;
    bool m_started = false;
    std::vector<Folder> m_folders; // Sorted by path. Several can share a watch.
    struct SearchFolder {
        QString path; // As Qt uses it, links and all.
        QByteArray target;
    };
    // The folders of PATH, which Platinum never changes while it runs.
    std::optional<std::vector<SearchFolder>> m_search;
    QSet<QString> m_changed;
};
}
