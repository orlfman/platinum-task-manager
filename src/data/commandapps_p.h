// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "evidence_p.h"
#include "systemdata.h"
#include "disk/diskmounts.h"

#include <memory>
#include <tuple>
#include <vector>

namespace About
{
// Only present when the display owner is in a login scope. All access is
// serialized by MemoryCollector. No command or private arguments retained.
class CommandApps
{
public:
    static bool isShell(const QString &exe);
    // Where errors go from here on. It has to live longer.
    void report(Evidence &evidence) { m_evidence = &evidence; }
    bool refresh(const SystemPaths &paths);
    // Only which mounts to avoid, while the claims stay as they are.
    bool refreshMounts(const SystemPaths &paths);
    // For an action: the next index reads every program again. Only the claims
    // from files that can't be read any more stay. They never allow anything.
    void readAgain();
    // One index: begin, add every entry, finish. It may be given up in between.
    void beginIndex(const QSet<QString> &shells);
    void add(const QString &id, const QString &word, bool candidate);
    void finishIndex();
    // What the index says. Reading again can change it although no entry differs.
    using Claims = std::tuple<QHash<QString, QString>, QHash<QString, QString>, QHash<QString, QString>,
                              QHash<QString, QString>, QSet<QString>>;
    Claims claims() const { return {m_direct, m_python, m_shellScripts, m_electron, m_oldClaims}; }
    // All that a later reading depends on, also which files an entry had before
    // it became unreadable. Those claims are still vetoes (#722).
    struct State;
    std::shared_ptr<const State> save() const;
    void restore(const State &state);
    // The app that a command line names, or an empty ID. Nothing at all if a claim
    // from a file that can't be read any more stands against it: then it's not
    // known whose the process is, and what started it is no answer (#705).
    std::optional<QString> owner(const QDir &process, const QString &exe, bool denied, bool login = false);

private:
    struct Stamp {
        QByteArray path;
        quint64 device = 0, inode = 0;
        qint64 size = 0, seconds = 0, nanos = 0;
        bool absent = false; // Only a definite miss allows PATH search to continue.
        bool operator==(const Stamp &) const = default;
    };
    struct Links {
        QList<QByteArray> folders;
        bool file = false;
        int accessError = 0;
    };
    Stamp resolve(const QByteArray &path, QByteArray *contents = nullptr,
                  Links *links = nullptr) const;
    struct Source {
        QString id, word;
        bool candidate = false, identifies = false;
        QString file{}, bundle{};
        bool script = false, readable = false, python = false, shell = false, resolved = false;
    };
    struct Watch {
        QByteArray path;
        Stamp stamp;
        QStringList ids;
    };
    void watch(const QByteArray &path, const QString &id, const Stamp *stamp = nullptr);
    void read(Source &source);
    void rebuild();
    QString lookup(const QString &path) const;
    QString program(const QString &word, const QString &id = {});
    Evidence m_own;
    Evidence *m_evidence = &m_own;
    DiskMountWatch m_watch;
    QList<QByteArray> m_blocked;
    bool m_ready = false;
    std::vector<Watch> m_stamps;
    std::vector<Source> m_sources;
    QHash<QString, QString> m_direct, m_python, m_shellScripts, m_electron;
    QSet<QString> m_oldClaims; // Files and bundles in them.
    QSet<QString> m_seen, m_dirty, m_shells;
};

struct CommandApps::State {
    std::vector<Source> sources;
    QSet<QString> shells;
    Claims claims;
};
}
