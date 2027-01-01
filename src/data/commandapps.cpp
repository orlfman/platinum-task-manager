// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "commandapps_p.h"
#include "progress_p.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QScopeGuard>

#include <fcntl.h>
#include <linux/limits.h>
#include <linux/openat2.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
bool local(const QByteArray &type)
{
    return type == "ext2" || type == "ext3" || type == "ext4" || type == "xfs" || type == "btrfs"
        || type == "f2fs" || type == "bcachefs" || type == "zfs" || type == "erofs" || type == "squashfs"
        || type == "tmpfs";
}

bool shell(QStringView name)
{
    return name == u"sh" || name == u"bash" || name == u"dash" || name == u"ash"
        || name == u"zsh" || name == u"ksh" || name == u"mksh" || name == u"fish";
}

bool python(const QString &name)
{
    static const QRegularExpression pattern(uR"(^(?:python|pypy)[0-9]*(?:\.[0-9]+)?t?$)"_s);
    return pattern.match(name).hasMatch();
}

bool electron(const QString &name)
{
    static const QRegularExpression pattern(u"^electron[0-9]*$"_s);
    return pattern.match(name).hasMatch();
}

QString bundlePath(const QByteArray &script)
{
    // Recognize a small, complete wrapper, never search arbitrary shell
    // text for an exec. A here-document or continuation can make an
    // otherwise literal line data. Keep the packaged Bitwarden prelude.
    if (!script.startsWith("#!") || !script.isValidUtf8() || script.contains('\0') || script.contains('\\'))
        return {};
    // Only spaces and horizontal tabs separate shell words. QString's
    // trimmed() would also strip characters that are part of a command.
    static const QRegularExpression shell(
        uR"(^#![ \t]*(?:/usr/bin/env[ \t]+|/(?:usr/)?bin/)(?:sh|bash|dash)[ \t]*$)"_s);
    static const QRegularExpression ignored(uR"(^[ \t]*(?:#.*)?$)"_s);
    static const QRegularExpression setup(
        uR"(^[ \t]*(?:(?:export[ \t]+)?[A-Za-z_][A-Za-z_0-9]*=[A-Za-z0-9_./:+-]*)"
        uR"(|ulimit[ \t]+-c[ \t]+[0-9]+|cd[ \t]+/[A-Za-z0-9_./+-]+)[ \t]*$)"_s);
    static const QRegularExpression literal(
        uR"(^[ \t]*exec[ \t]+(?:/[A-Za-z0-9_./+-]*/)?electron[0-9]*[ \t]+)"
        uR"re((?:"(/[^"$`]+)"|(/[A-Za-z0-9_./+@:-]+)))re"
        uR"((?:[ \t]+(?:[A-Za-z0-9_./+=@:-]+|"\$@"|\$@))*[ \t]*$)"_s);
    const auto lines = QString::fromUtf8(script).split(u'\n');
    if (!shell.match(lines.first()).hasMatch())
        return {};
    QString bundle;
    for (auto it = lines.cbegin() + 1; it != lines.cend(); ++it) {
        const auto &line = *it;
        if (ignored.match(line).hasMatch())
            continue;
        if (!bundle.isEmpty())
            return {};
        if (setup.match(line).hasMatch())
            continue;
        const auto match = literal.match(line);
        if (!match.hasMatch())
            return {};
        bundle = match.captured(1) + match.captured(2);
    }
    return bundle;
}

void claim(QHash<QString, QString> &index, const QString &path, const QString &id)
{
    if (!path.isEmpty())
        index.insert(path, index.contains(path) ? QString() : id);
}
}

bool CommandApps::refreshMounts(const SystemPaths &paths)
{
    if (!m_ready || paths.root != u"/" || m_watch.changed()) {
        const auto list = readDiskMounts(paths, &m_watch);
        QList<QByteArray> blocked;
        bool root = false;
        if (list) {
            for (const auto &mount : *list) {
                root |= mount.path == "/";
                if (!local(mount.type))
                    blocked.insert(std::lower_bound(blocked.begin(), blocked.end(), mount.path), mount.path);
            }
        }
        const bool ready = root && !blocked.contains("/");
        if (ready != m_ready || blocked != m_blocked) {
            m_ready = ready;
            m_blocked = std::move(blocked);
            return true;
        }
    }
    return false;
}

bool CommandApps::refresh(const SystemPaths &paths)
{
    const bool reset = refreshMounts(paths);
    for (const auto &item : m_stamps) {
        if (reset || resolve(item.path) != item.stamp) {
            for (const auto &id : item.ids)
                m_dirty.insert(id);
        }
    }
    if (!reset && m_dirty.isEmpty())
        return false;
    rebuild();
    return true;
}

// Check each component against the mount table before touching it. Walk
// relative to the pinned parent and read links ourselves, including relative
// links with "..". Never open a FIFO or device for reading.
CommandApps::Stamp CommandApps::resolve(const QByteArray &path, QByteArray *contents,
                                        Links *followed) const
{
    if (!m_ready || !path.startsWith('/') || path.size() >= PATH_MAX || path.contains('\0'))
        return {};
    if (!m_evidence->begin("follow", path))
        return {};
    const auto done = qScopeGuard(Progress::made);
    Stamp missing;
    missing.absent = true;
    // For PATH, test the already checked file descriptor. Reopening the
    // name could follow a different link or cross into a blocked mount.
    const auto stamp = [&](const QByteArray &name, int fd, const struct stat &st) -> Stamp {
        if (followed && !contents && m_evidence->begin("look", name) && uninterrupted([&] { return ::faccessat(fd, "", X_OK, AT_EMPTY_PATH); }) != 0) {
            followed->accessError = errno;
            if (errno != EINVAL && errno != ENOSYS) // A kernel before 5.8.
                m_evidence->check(errno, name);
        }
        return {name, st.st_dev, st.st_ino, st.st_size, st.st_ctim.tv_sec, st.st_ctim.tv_nsec};
    };
    // Most updates only check plain paths on the root mount. Ask the
    // kernel for that exact walk in one call. Any link or mount needs the
    // component walk below. Reject forbidden prefixes even in fixtures.
    const auto blocked = [this](QByteArrayView path) {
        return std::binary_search(m_blocked.cbegin(), m_blocked.cend(), path);
    };
    const bool folder = path.endsWith('/');
    if (!contents && !path.contains("//") && !path.contains("/..") && !path.contains("/./") && !path.startsWith("/proc/")) {
        for (qsizetype slash = path.indexOf('/', 1); slash >= 0; slash = path.indexOf('/', slash + 1)) {
            if (blocked(QByteArrayView(path).first(slash)))
                return {};
        }
        if (blocked(path))
            return {};
        open_how how{};
        how.flags = O_PATH | O_CLOEXEC;
        how.resolve = RESOLVE_NO_SYMLINKS | RESOLVE_NO_XDEV;
        const int fd = int(uninterrupted([&] { return ::syscall(SYS_openat2, AT_FDCWD, path.constData(), &how, sizeof(how)); }));
        if (fd >= 0) {
            struct stat st{};
            const bool known = m_evidence->begin("status", path) && uninterrupted([&] { return ::fstat(fd, &st); }) == 0;
            if (!known)
                m_evidence->fail(path);
            const bool valid = known && (folder ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
            const auto result = valid ? stamp(path, fd, st) : Stamp{};
            ::close(fd);
            return result;
        }
        switch (errno) {
        case ENOENT:
            return missing;
        case EXDEV:
        case EINVAL:
        case ENOSYS: // A kernel before 5.6.
        case E2BIG:
        case EAGAIN:
            break;
        default:
            // The walk would meet an error, too, but may not begin any more (#777).
            if (!Evidence::absent(errno)) {
                m_evidence->fail(path);
                return {};
            }
        }
    }
    QByteArray name;
    auto parts = path.split('/');
    int directory = AT_FDCWD;
    const auto closeDir = qScopeGuard([&] { if (directory >= 0) ::close(directory); });
    int links = 0;
    while (!parts.isEmpty()) {
        const auto word = parts.takeFirst();
        if (word.isEmpty() || word == ".")
            continue;
        if (word == "..") {
            if (followed && !name.isEmpty())
                followed->folders.append(name + '/'); // It has to be there, too (#704).
            name.truncate(std::max<qsizetype>(0, name.lastIndexOf('/')));
        } else {
            name += '/' + word;
        }
        if (blocked(name) || name == "/proc" || name.size() >= PATH_MAX)
            return {};
        if (!m_evidence->begin("open", name))
            return {};
        const auto component = directory < 0 ? '/' + word : word;
        const int fd = uninterrupted([&] { return ::openat(directory, component.constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC); });
        if (fd < 0) {
            m_evidence->check(errno, name);
            return errno == ENOENT ? missing : Stamp{};
        }
        struct stat st{};
        if (!m_evidence->begin("status", name) || uninterrupted([&] { return ::fstat(fd, &st); }) != 0) {
            m_evidence->fail(name);
            ::close(fd);
            return {};
        }
        if (S_ISLNK(st.st_mode)) {
            if (followed) {
                followed->file |= parts.isEmpty();
                followed->folders.append(name.first(name.lastIndexOf('/') + 1));
            }
            char link[PATH_MAX];
            const auto size = !m_evidence->begin("link", name) ? 0
                : uninterrupted([&] { return ::readlinkat(fd, "", link, sizeof(link)); });
            if (size < 0)
                m_evidence->check(errno, name);
            ::close(fd);
            if (size <= 0 || size == sizeof(link) || ++links > 40)
                return {};
            if (*link == '/') {
                if (directory >= 0)
                    ::close(directory);
                directory = AT_FDCWD;
                name.clear();
            } else {
                name.truncate(name.lastIndexOf('/'));
            }
            parts = QByteArray(link, size).split('/') + parts;
            continue;
        }
        if (directory >= 0)
            ::close(directory);
        directory = fd;
        if (S_ISDIR(st.st_mode)) {
            if (folder && parts.size() == 1 && parts.front().isEmpty())
                return stamp(name, fd, st);
            continue;
        }
        if (!parts.isEmpty() || !S_ISREG(st.st_mode))
            return {};
        if (contents) {
            // Keep the metadata even when access is denied. A null result
            // means unreadable, an empty one means no usable script.
            const auto text = m_evidence->read(fd, name, st.st_size > 16384 ? 256 : 16385);
            if (!text)
                return stamp(name, fd, st);
            *contents = "";
            if (st.st_size > 16384) {
                // A complete interpreter line is enough for Python. Never
                // pass a partial wrapper body to the Electron rule.
                if (text->size() != 256)
                    return {};
                const auto newline = text->indexOf('\n');
                if (newline >= 0 && text->startsWith("#!"))
                    *contents = text->first(newline + 1);
            } else if (text->startsWith("#!")) {
                if (text->size() != st.st_size)
                    return {};
                *contents = *text;
            }
        }
        return stamp(name, fd, st);
    }
    return {};
}

QString CommandApps::lookup(const QString &path) const
{
    return QFile::decodeName(resolve(QFile::encodeName(path)).path);
}

QString CommandApps::program(const QString &word, const QString &id)
{
    if (word.startsWith(u'/'))
        return word;
    if (word.isEmpty() || word.contains(u'/'))
        return {};
    for (const auto &dir : qEnvironmentVariable("PATH").split(u':')) {
        if (!dir.startsWith(u'/'))
            return {};
        const auto candidate = dir + u'/' + word;
        const auto path = QFile::encodeName(candidate);
        Links links;
        const auto file = resolve(path, nullptr, &links);
        if (!file.path.isEmpty()) {
            if (!links.accessError)
                return candidate;
            if (links.accessError != EACCES)
                return {};
        }
        if (!id.isEmpty()) {
            // A broken link may start working without a change in this
            // directory. Keep the path itself in that case.
            if (file.absent && !links.file)
                watch(QFile::encodeName(dir + u'/'), id);
            else
                watch(path, id, &file);
        }
        // A blocked mount, link loop or failed lookup can conceal the
        // actual first executable. Never substitute a later program.
        if (file.path.isEmpty() && !file.absent)
            return {};
    }
    return {};
}

void CommandApps::watch(const QByteArray &path, const QString &id, const Stamp *stamp)
{
    for (auto &item : m_stamps) {
        if (item.path == path) {
            item.ids.append(id);
            return;
        }
    }
    m_stamps.push_back({path, stamp ? *stamp : resolve(path), {id}});
}

void CommandApps::read(Source &source)
{
    QByteArray script;
    const auto path = QFile::encodeName(program(source.word, source.id));
    Links links;
    const auto file = resolve(path, &script, &links);
    // Even an empty, binary or oversized file can become a rival script
    // in place without changing its directory.
    if (!path.isEmpty()) {
        for (const auto &dir : std::as_const(links.folders))
            watch(dir, source.id);
        watch(file.path.isEmpty() ? path : file.path, source.id, &file);
    }

    source.readable = !file.path.isEmpty() && !script.isNull();
    source.resolved = source.python = source.shell = source.script = false;
    if (!source.readable)
        return; // Old claims veto rivals until we can read the file again.
    source.file = QFile::decodeName(file.path);
    source.identifies = source.candidate && !m_shells.contains(source.file)
        && source.file != u"/usr/bin/snap" && !commandRuntime(source.file);
    const auto newline = script.indexOf('\n');
    if (source.identifies && newline > 2 && script.startsWith("#!")) {
        const auto line = script.sliced(2, newline - 2).simplified().split(' ');
        const auto interpreter = line.first().endsWith("/env") && line.size() > 1 ? line[1] : line.first();
        const bool direct = line.size() == 1 && interpreter.startsWith('/');
        const bool env = line.size() == 2 && line.first().startsWith('/') && line.first().endsWith("/env");
        source.script = shell(QString::fromUtf8(interpreter).section(u'/', -1));
        source.shell = source.script && file.size <= 16384 && (direct || env);
        source.python = python(QString::fromUtf8(interpreter).section(u'/', -1));
    }
    const auto bundle = QFile::encodeName(bundlePath(script));
    if (bundle.isEmpty()) {
        source.bundle.clear();
        return;
    }
    const auto target = resolve(bundle);
    watch(bundle, source.id, &target);
    source.resolved = !target.path.isEmpty();
    if (source.resolved)
        source.bundle = QFile::decodeName(target.path);
}

std::shared_ptr<const CommandApps::State> CommandApps::save() const
{
    return std::make_shared<const State>(State{m_sources, m_shells, claims()});
}

void CommandApps::restore(const State &state)
{
    m_sources = state.sources;
    m_shells = state.shells;
    std::tie(m_direct, m_python, m_shellScripts, m_electron, m_oldClaims) = state.claims;
    // What was half read isn't watched. Everything is read again the next time.
    m_stamps.clear();
    m_seen.clear();
    m_dirty.clear();
    readAgain();
}

void CommandApps::readAgain()
{
    for (const auto &source : m_sources)
        m_dirty.insert(source.id);
}

void CommandApps::beginIndex(const QSet<QString> &shells)
{
    m_seen.clear(); // Of one that was given up (#703).
    if (m_shells != shells) {
        m_shells = shells;
        readAgain(); // Which script is an app depends on them (#701).
    }
}

void CommandApps::add(const QString &id, const QString &word, bool candidate)
{
    m_seen.insert(id);
    for (auto &source : m_sources) {
        if (source.id != id)
            continue;
        if (source.word != word || source.candidate != candidate) {
            // Lost access to the same program keeps its rival claims.
            // A replacement Exec word has no claim on the old files.
            if (source.word != word) {
                source.file.clear();
                source.bundle.clear();
            }
            source.word = word;
            source.candidate = candidate;
            m_dirty.insert(id);
        }
        return;
    }
    m_sources.push_back({id, word, candidate});
    m_dirty.insert(id);
}

void CommandApps::finishIndex()
{
    std::erase_if(m_sources, [this](const Source &source) {
        if (m_seen.contains(source.id))
            return false;
        m_dirty.insert(source.id);
        return true;
    });
    m_seen.clear();
    rebuild();
}

void CommandApps::rebuild()
{
    m_direct.clear();
    m_python.clear();
    m_shellScripts.clear();
    m_electron.clear();
    m_oldClaims.clear();
    std::erase_if(m_stamps, [this](Watch &item) {
        item.ids.removeIf([this](const QString &id) { return m_dirty.contains(id); });
        return item.ids.isEmpty();
    });
    for (auto &source : m_sources) {
        if (m_dirty.contains(source.id))
            read(source);
        claim(m_direct, source.file, source.readable && source.identifies ? source.id : QString());
        if (source.script)
            claim(m_shellScripts, source.file, source.shell ? source.id : QString());
        if (source.python)
            claim(m_python, source.file, source.id);
        claim(m_electron, source.bundle, source.resolved ? source.id : QString());
        if (!source.readable)
            m_oldClaims.insert(source.file);
        if (!source.resolved)
            m_oldClaims.insert(source.bundle);
    }
    m_oldClaims.remove(QString());
    m_dirty.clear();
}

bool CommandApps::isShell(const QString &exe)
{
    return shell(QStringView(exe).sliced(exe.lastIndexOf(u'/') + 1));
}

std::optional<QString> CommandApps::owner(const QDir &process, const QString &exe, bool denied, bool login)
{
    const auto name = exe.section(u'/', -1);
    const bool script = login && !denied && shell(name);
    if (!m_ready || (!denied && !script && !python(name) && !electron(name)))
        return QString();
    const auto known = [this](const QHash<QString, QString> &index, const QString &file) -> std::optional<QString> {
        if (m_oldClaims.contains(file))
            return std::nullopt;
        const auto id = index.value(file);
        // A script can also be the program of another entry.
        return &index == &m_electron || m_direct.value(file) == id ? id : QString();
    };
    QFile cmd(process.filePath(u"cmdline"_s));
    if (!m_evidence->begin("command", QFile::encodeName(cmd.fileName())) || !cmd.open(QIODevice::ReadOnly))
        return QString();
    const auto bytes = cmd.read(4096);
    if (cmd.error() != QFileDevice::NoError || !bytes.endsWith('\0') || bytes.startsWith('\0'))
        return QString();
    // Electron can replace argv separators with spaces and pad with zeros.
    // Only the kernel's exact executable prefix gives a known boundary.
    // Another space could be part of an option value or a longer bundle
    // path, even if the shorter prefix is a registered app (#667).
    if (!denied && electron(exe.section(u'/', -1))) {
        QByteArrayView joined(bytes);
        while (joined.endsWith('\0'))
            joined.chop(1);
        if (!joined.contains('\0')) {
            const auto prefix = QFile::encodeName(exe) + ' ';
            if (bytes.size() == 4096 || !joined.startsWith(prefix))
                return QString();
            const auto bundle = joined.sliced(prefix.size());
            if (!bundle.startsWith('/') || bundle.contains(' '))
                return QString();
            return known(m_electron, lookup(QFile::decodeName(bundle.toByteArray())));
        }
    }
    const auto words = bytes.chopped(1).split('\0');
    if (script) {
        if (words.size() < 2 || words.front().startsWith('-') || !words[1].startsWith('/'))
            return QString();
        // A chroot can share the host mount namespace but resolve the
        // very same absolute argument to a different script.
        struct stat host{}, root{};
        const auto link = QFile::encodeName(process.filePath(u"root"_s));
        if (uninterrupted([&] { return ::stat("/", &host); })) {
            m_evidence->fail("/");
            return QString();
        }
        if (!m_evidence->begin("follow", link))
            return QString();
        const int result = uninterrupted([&] { return ::stat(link.constData(), &root); });
        const int error = errno;
        Progress::made();
        if (result) {
            if (error != ESRCH) // It has ended.
                m_evidence->check(error, link);
            return QString();
        }
        if (host.st_dev != root.st_dev || host.st_ino != root.st_ino)
            return QString();
        return known(m_shellScripts, lookup(QFile::decodeName(words[1])));
    }
    auto programPath = exe;
    if (denied) {
        const auto &first = words.front();
        QFile comm(process.filePath(u"comm"_s));
        if (first.startsWith("/proc/") || !comm.open(QIODevice::ReadOnly))
            return QString();
        auto name = comm.read(17);
        if (name.endsWith('\n'))
            name.chop(1);
        if (name.isEmpty() || name != first.mid(first.lastIndexOf('/') + 1, 15))
            return QString();
        programPath = lookup(program(QFile::decodeName(first)));
        // A hidden interpreter can put the script itself in argv[0].
        // Never give that script a second chance as a direct executable.
        if (programPath.isEmpty() || m_shellScripts.contains(programPath))
            return QString();
    }
    const auto runtime = programPath.section(u'/', -1);
    if (words.size() >= 2 && python(runtime)) {
        return known(m_python, lookup(QFile::decodeName(words[1])));
    }
    if (!electron(runtime))
        return denied && !commandRuntime(programPath) ? known(m_direct, programPath) : QString();
    // An unseen tail might contain --type=.
    if (bytes.size() == 4096)
        return QString();
    QString file;
    for (qsizetype i = 1; i < words.size(); ++i) {
        const auto &word = words[i];
        if (word.startsWith("--type="))
            return QString();
        if (!file.isEmpty())
            continue;
        if (word.startsWith('/')) {
            file = QFile::decodeName(word);
            continue;
        }
        if (word.startsWith("--require=") || !word.startsWith("--")
            || !(word.indexOf('=') > 2 || word.startsWith("--enable-") || word.startsWith("--disable-")
                 || word.startsWith("--no-") || word.startsWith("--ozone-")))
            return QString();
    }
    return known(m_electron, lookup(file));
}
}
