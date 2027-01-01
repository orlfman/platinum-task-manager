// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "programwatch_p.h"
#include "progress_p.h"

#include <QDir>
#include <QFile>

#include <algorithm>
#include <cerrno>
#include <linux/limits.h>
#include <ranges>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
ProgramWatch::~ProgramWatch()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

std::optional<ProgramWatch::Stamp> ProgramWatch::stamp(const QByteArray &path)
{
    if (!m_evidence->begin("look", path))
        return std::nullopt;
    struct stat st{};
    const int result = uninterrupted([&] { return ::lstat(path.constData(), &st); });
    const int error = errno;
    Progress::made();
    if (result != 0) {
        m_evidence->check(error, path);
        return std::nullopt;
    }
    // The contents of a folder have names of their own.
    if (S_ISDIR(st.st_mode))
        return Stamp{st.st_dev, st.st_ino, 0, 0, 0, st.st_mode};
    return Stamp{st.st_dev, st.st_ino, st.st_size, st.st_ctim.tv_sec, st.st_ctim.tv_nsec, st.st_mode};
}

void ProgramWatch::report(const Name &name)
{
    if (name.shared)
        m_changed.insert({});
    for (const auto &id : name.ids)
        m_changed.insert(id);
}

std::optional<ProgramWatch::Stamp> ProgramWatch::remember(const QByteArray &folder, const QByteArray &name,
                                                       const QString &id, bool last)
{
    if (!m_started) {
        m_started = true;
        m_fd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    }
    auto known = std::ranges::lower_bound(m_folders, folder, {}, &Folder::path);
    if (known == m_folders.end() || known->path != folder) {
        // Without a watch, changed() looks at the names itself.
        const int watch = m_fd < 0 || !m_evidence->begin("watch", folder) ? -1 : ::inotify_add_watch(m_fd, folder.isEmpty() ? "/" : folder.constData(),
            IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF
                | IN_ONLYDIR);
        known = m_folders.insert(known, {folder, watch, {}});
    }
    auto &names = known->names;
    auto found = std::ranges::lower_bound(names, name, {}, &Name::name);
    if (found == names.end() || found->name != name)
        found = names.insert(found, {name, std::nullopt, {}});
    auto &entry = *found;
    if (entry.shared && !last)
        return entry.stamp; // If it's another one by now, changed() will say so.
    const auto current = stamp(folder + '/' + name);
    if (entry.stamp != current)
        report(entry); // Its notification may still be waiting.
    entry.stamp = current;
    // Many programs share the folders on the way. A change there is everyone's.
    if (!last && current && S_ISDIR(current->mode))
        entry.shared = true;
    else if (!entry.ids.contains(id))
        entry.ids.append(id);
    return current;
}

std::optional<QByteArray> ProgramWatch::follow(const QString &path, const QString &id)
{
    if (!path.startsWith(u'/'))
        return std::nullopt;
    QByteArray folder;
    auto parts = QFile::encodeName(path).split('/');
    for (int links = 0; !parts.isEmpty();) {
        const auto part = parts.takeFirst();
        if (part.isEmpty() || part == ".")
            continue;
        if (part == "..") {
            folder.truncate(std::max<qsizetype>(0, folder.lastIndexOf('/')));
            continue;
        }
        // Nothing is remembered below a folder that ".." leaves again, so it needs
        // the ID itself, like the last one (#697).
        const auto next = std::ranges::find_if(parts, [](const QByteArray &rest) { return !rest.isEmpty() && rest != "."; });
        const auto found = remember(folder, part, id, next == parts.end() || *next == "..");
        if (!found)
            return std::nullopt;
        if (S_ISLNK(found->mode)) {
            char target[PATH_MAX];
            const auto link = folder + '/' + part;
            if (!m_evidence->begin("follow", link))
                return std::nullopt;
            const auto size = uninterrupted([&] { return ::readlink(link.constData(), target, sizeof(target)); });
            if (size < 0 && errno == EINVAL && ++links <= 40) {
                parts.prepend(part); // Replaced by a file just now. Look again.
                continue;
            }
            if (size < 0)
                m_evidence->check(errno, link);
            if (size <= 0 || size == sizeof(target) || ++links > 40)
                return std::nullopt;
            if (*target == '/')
                folder.clear();
            parts = QByteArray(target, size).split('/') + parts;
        } else {
            folder += '/' + part;
        }
    }
    return folder;
}

// Like QStandardPaths::findExecutable(), which hides errors.
QString ProgramWatch::search(const QString &program, const QString &id)
{
    if (program.isEmpty() || program.startsWith(u'/')) {
        follow(program, id);
        return m_evidence->executable(program) ? QDir::cleanPath(program) : QString();
    }
    // Qt removes ".." from the text, whatever the folder before it is.
    const auto absolute = [](const QString &path) { return QDir::cleanPath(QDir::current().absoluteFilePath(path)); };
    const auto folders = [&] {
        auto list = qgetenv("PATH");
        if (list.isNull()) { // As Qt does.
            list.resize(qsizetype(::confstr(_CS_PATH, nullptr, 0)));
            ::confstr(_CS_PATH, list.data(), size_t(list.size()));
            list.chop(list.endsWith('\0'));
        }
        auto result = QFile::decodeName(list).split(u':', Qt::SkipEmptyParts);
        for (auto &folder : result)
            folder = absolute(folder);
        return result;
    };
    if (program.contains(u'/')) {
        // Not in the specification of menu entries, but Qt looks in PATH, too.
        for (const auto &folder : folders()) {
            // Qt looks for the full path, but starts the shortened one (#698).
            const auto path = folder + u'/' + program;
            follow(path, id);
            follow(QDir::cleanPath(path), id);
            if (m_evidence->executable(path))
                return QDir::cleanPath(path);
        }
        return {};
    }
    if (!m_search) {
        // Every search depends on these, so a change of one is everyone's.
        m_search.emplace();
        for (const auto &folder : folders()) {
            const auto path = follow(folder, {});
            if (!path)
                continue;
            if (const auto info = m_evidence->look(QFile::encodeName(folder)); info && S_ISDIR(info->st_mode))
                m_search->push_back({folder, *path});
        }
    }
    const auto name = QFile::encodeName(program);
    for (const auto &folder : *m_search) {
        const auto found = remember(folder.target, name, id, true);
        if (!found)
            continue;
        if (S_ISLNK(found->mode))
            follow(QFile::decodeName(folder.target + '/' + name), id);
        if (const auto path = folder.path + u'/' + program; m_evidence->executable(path))
            return QDir::cleanPath(path);
    }
    return {};
}

void ProgramWatch::forget(const QString &id)
{
    QList<int> unused;
    // From the end, so that the folders below one have been emptied before it.
    for (auto &folder : m_folders | std::views::reverse) {
        for (auto &name : folder.names) {
            name.ids.removeOne(id);
            if (name.shared) {
                const auto path = folder.path + '/' + name.name;
                const auto below = std::ranges::lower_bound(m_folders, path, {}, &Folder::path);
                name.shared = below != m_folders.end() && below->path == path && !below->names.empty();
            }
        }
        std::erase_if(folder.names, [](const Name &name) { return !name.shared && name.ids.isEmpty(); });
        if (folder.names.empty() && folder.watch >= 0)
            unused.append(folder.watch);
    }
    std::erase_if(m_folders, [](const Folder &folder) { return folder.names.empty(); });
    for (const int watch : std::as_const(unused)) {
        // Another path to the same folder may still need it.
        if (std::ranges::find(m_folders, watch, &Folder::watch) == m_folders.end())
            ::inotify_rm_watch(m_fd, watch);
    }
}

QSet<QString> ProgramWatch::changed(bool look)
{
    alignas(inotify_event) char events[4096];
    ssize_t count = 0;
    while (m_fd >= 0 && ((count = ::read(m_fd, events, sizeof(events))) > 0 || (count < 0 && errno == EINTR))) {
        for (ssize_t offset = 0; offset < count;) {
            const auto &event = *reinterpret_cast<const inotify_event *>(events + offset);
            offset += sizeof(inotify_event) + event.len;
            if (event.mask & IN_Q_OVERFLOW)
                m_changed.insert({}); // Also the end of a watch can be lost (#700).
            const bool gone = event.mask & (IN_IGNORED | IN_UNMOUNT | IN_DELETE_SELF | IN_MOVE_SELF);
            for (auto &folder : m_folders) {
                if (folder.watch != event.wd)
                    continue;
                if (gone) {
                    // The path may lead elsewhere now. Look at it from here on.
                    for (const auto &name : folder.names)
                        report(name);
                    folder.watch = -1;
                } else if (event.len) {
                    const auto name = QByteArrayView(event.name);
                    if (const auto found = std::ranges::lower_bound(folder.names, name, {}, &Name::name);
                        found != folder.names.end() && found->name == name) {
                        // Remember it, or reading the entry again finds the change once more.
                        found->stamp = stamp(folder.path + '/' + found->name);
                        report(*found);
                    }
                }
            }
            if (gone && !(event.mask & IN_IGNORED))
                ::inotify_rm_watch(m_fd, event.wd);
        }
    }
    for (auto &folder : m_folders) {
        if (!look && folder.watch >= 0)
            continue;
        for (auto &name : folder.names) {
            if (const auto current = stamp(folder.path + '/' + name.name); current != name.stamp) {
                name.stamp = current;
                report(name);
            }
        }
    }
    return std::exchange(m_changed, {});
}
}
