// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "evidence_p.h"

#include "progress_p.h"

#include <KConfigGroup>
#include <KDesktopFile>

#include <QDir>
#include <QFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <sys/inotify.h>
#include <unistd.h>

namespace About
{
bool Evidence::absent(int error)
{
    return error == ENOENT || error == ENOTDIR || error == ELOOP || error == ENAMETOOLONG || error == EACCES || error == EPERM;
}

void Evidence::fail(const QByteArray &path)
{
    if (!m_failed)
        m_file = QFile::decodeName(path);
    m_failed = true;
}

bool Evidence::begin(const char *what, const QByteArray &path)
{
    Progress::made(); // What came before is done.
    if (Progress::abandoned()) {
        fail(path);
        return false;
    }
    if (Progress::Question::over()) {
        m_dropped |= !m_failed;
        m_failed = true;
        return false;
    }
    Progress::about(what, path.constData());
    return true;
}

// The end of the last access of a function counts as progress, too.
class Evidence::Access
{
public:
    Access(Evidence &evidence, const char *what, const QByteArray &path) : m_allowed(evidence.begin(what, path)) {}
    ~Access() { Progress::made(); }
    explicit operator bool() const { return m_allowed; }

private:
    const bool m_allowed;
};

std::optional<struct stat> Evidence::look(const QByteArray &path)
{
    const Access access(*this, "look", path);
    if (!access)
        return std::nullopt;
    struct stat info{};
    if (uninterrupted([&] { return ::stat(path.constData(), &info); }) == 0)
        return info;
    check(errno, path);
    return std::nullopt;
}

bool Evidence::regular(const QString &path)
{
    const auto info = look(QFile::encodeName(path));
    return info && S_ISREG(info->st_mode);
}

bool Evidence::executable(const QString &path)
{
    if (!regular(path))
        return false;
    const auto native = QFile::encodeName(path);
    const Access access(*this, "look", native);
    if (!access)
        return false;
    if (uninterrupted([&] { return ::access(native.constData(), X_OK); }) == 0)
        return true;
    check(errno, native);
    return false;
}

QString Evidence::resolve(const QString &path)
{
    const auto native = QFile::encodeName(path);
    const Access access(*this, "follow", native);
    if (!access)
        return {};
    const std::unique_ptr<char, decltype(&std::free)> real(
        uninterrupted([&] { return ::realpath(native.constData(), nullptr); }), &std::free);
    if (real)
        return QFile::decodeName(real.get());
    check(errno, native);
    return {};
}

std::optional<QByteArray> Evidence::read(const QString &path, qsizetype most)
{
    const auto native = QFile::encodeName(path);
    const Access access(*this, "open", native);
    if (!access)
        return std::nullopt;
    // Only looks at it. A pipe or device isn't opened by that.
    const int file = uninterrupted([&] { return ::open(native.constData(), O_PATH | O_CLOEXEC); });
    if (file < 0) {
        check(errno, native);
        return std::nullopt;
    }
    auto result = read(file, native, most);
    ::close(file);
    return result;
}

std::optional<QByteArray> Evidence::read(int file, const QByteArray &name, qsizetype most)
{
    const Access access(*this, "status", name);
    if (!access)
        return std::nullopt;
    struct stat info{};
    if (uninterrupted([&] { return ::fstat(file, &info); }) != 0) {
        fail(name);
        return std::nullopt;
    }
    if (!S_ISREG(info.st_mode))
        return std::nullopt;
    if (!begin("open", name))
        return std::nullopt;
    // The very same file, whatever the name leads to by now.
    const auto link = "/proc/self/fd/" + QByteArray::number(file);
    const int fd = uninterrupted([&] { return ::open(link.constData(), O_RDONLY | O_CLOEXEC); });
    if (fd < 0) {
        check(errno, name);
        return std::nullopt;
    }
    QByteArray bytes(std::min<qsizetype>(most, info.st_size + 1), Qt::Uninitialized);
    qsizetype size = 0;
    ssize_t count = 1;
    while (count > 0 && size < most) {
        if (size == bytes.size()) // It has grown.
            bytes.resize(std::min(most, size + 4096));
        if (!begin("read", name)) {
            count = -1; // The rest isn't known.
            break;
        }
        count = uninterrupted([&] { return ::read(fd, bytes.data() + size, size_t(bytes.size() - size)); });
        size += std::max<ssize_t>(count, 0);
    }
    ::close(fd);
    if (count < 0) {
        fail(name);
        return std::nullopt;
    }
    bytes.truncate(size);
    return bytes;
}

std::optional<QByteArray> Evidence::readAll(const QString &path, qsizetype most)
{
    auto bytes = read(path, most + 1);
    if (bytes && bytes->size() > most) {
        fail(QFile::encodeName(path));
        return std::nullopt;
    }
    return bytes;
}

int Evidence::watch(int inotify, const QByteArray &folder, uint32_t events)
{
    const Access access(*this, "watch", folder);
    if (!access)
        return -1;
    const int watch = uninterrupted([&] { return ::inotify_add_watch(inotify, folder.constData(), events); });
    // Whoever gets none looks at the folder next and would meet the error, too. But
    // that may not begin any more (#777).
    if (watch < 0 && errno != ENOSPC && errno != ENOMEM)
        check(errno, folder);
    return watch;
}

void Evidence::list(const QByteArray &folder, const std::function<void(const QByteArray &, unsigned char)> &found)
{
    const Access access(*this, "list", folder);
    if (!access)
        return;
    struct Close {
        void operator()(DIR *dir) const { ::closedir(dir); }
    };
    const std::unique_ptr<DIR, Close> dir(uninterrupted([&] { return ::opendir(folder.constData()); }));
    if (!dir) {
        check(errno, folder);
        return;
    }
    for (;;) {
        if (!begin("names", folder))
            return;
        const auto *entry = uninterrupted([&] {
            errno = 0;
            return ::readdir(dir.get());
        });
        if (!entry)
            break;
        const QByteArray name(entry->d_name);
        if (name == "." || name == "..")
            continue;
        auto type = entry->d_type;
        if (type == DT_UNKNOWN) { // Not every filesystem says it.
            struct stat info{};
            const auto path = folder + '/' + name;
            if (!begin("status", path))
                return;
            if (uninterrupted([&] { return ::lstat(path.constData(), &info); }) == 0)
                type = IFTODT(info.st_mode);
            else
                check(errno, path);
        }
        found(name, type);
    }
    if (errno)
        fail(folder);
}

EntryParser::EntryParser(QStringList desktops) : m_desktops(std::move(desktops)) {}
EntryParser::~EntryParser() = default;

void EntryParser::closeCopy()
{
    m_copy.reset();
}

void EntryParser::keep(const QMap<QString, QByteArray> &files)
{
    if (m_known.size() <= files.size() + 64)
        return;
    const QSet<QByteArray> paths(files.cbegin(), files.cend());
    m_known.removeIf([&](const auto &known) { return !paths.contains(known.key()); });
}

EntryText EntryParser::parse(const QByteArray &path, const QByteArray &text, Evidence &evidence)
{
    const std::array<size_t, 2> hashes{qHashBits(text.constData(), size_t(text.size()), 1),
                                       qHashBits(text.constData(), size_t(text.size()), 2)};
    if (const auto known = m_known.constFind(path);
        known != m_known.cend() && known->size == text.size() && known->hashes == hashes)
        return known->entry;
    // KConfig doesn't say either if it could read the copy. So that has one more
    // group at its end. Whoever knows its key has read everything before it.
    constexpr auto lastGroup = "Platinum Task Manager";
    const auto lastKey = "End-" + QByteArray::number(quint64(hashes[0]), 16) + QByteArray::number(quint64(hashes[1]), 16);
    const auto copied = text + "\n[" + lastGroup + "]\n" + lastKey + "=1\n";
    const auto failed = [&] {
        evidence.fail(QFile::encodeName(m_copy ? m_copy->fileName() : QDir::tempPath()));
        m_copy.reset(); // The next one gets a new copy.
        return EntryText();
    };
    const auto write = [&] {
        return m_copy->resize(0) && m_copy->seek(0) && m_copy->write(copied) == copied.size() && m_copy->flush();
    };
    if (!m_copy || !write()) {
        m_copy.reset();
        // In memory, if there is room (#730).
        for (const auto &folder : {QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation), QDir::tempPath()}) {
            if (folder.isEmpty())
                continue;
            m_copy = std::make_unique<QTemporaryFile>(folder + QStringLiteral("/platinum-task-manager-XXXXXX.desktop"));
            if (m_copy->open() && write())
                break;
            m_copy.reset();
        }
    }
    if (!m_copy)
        return failed();
    const KDesktopFile file(m_copy->fileName());
    if (!file.group(QString::fromLatin1(lastGroup)).hasKey(lastKey.constData()))
        return failed();
    const auto group = file.desktopGroup();
    const auto only = group.readXdgListEntry("OnlyShowIn"), exclude = group.readXdgListEntry("NotShowIn");
    EntryText entry{false, file.readName(), file.readIcon(), group.readEntry("Exec"), group.readEntry("StartupWMClass")};
    entry.visible = file.hasApplicationType() && !entry.name.isEmpty()
        && !group.readEntry("Hidden", false) && !group.readEntry("NoDisplay", false)
        && (only.isEmpty() || std::ranges::any_of(m_desktops, [&](const auto &name) { return only.contains(name); }))
        && std::ranges::none_of(m_desktops, [&](const auto &name) { return exclude.contains(name); });
    m_known.insert(path, {hashes, text.size(), entry});
    return entry;
}
}
