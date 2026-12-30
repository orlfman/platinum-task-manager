// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "iconfiles.h"
#include "data/detached_p.h"
#include "data/evidence_p.h"

#include <QBuffer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QPixmap>

#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>
#include <vector>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
struct Job {
    IconFiles *owner = nullptr;
    QString path;
    int size = 0;
    qreal scale = 1, screens = 1; // This one, and the largest of all.
    quint64 request = 0;
};

struct Queue {
    std::mutex mutex;
    std::deque<Job> waiting;
    IconFiles *current = nullptr; // Who the picture is for that is being read. Null: gone.
    bool running = false;
};
// Never destroyed, because its thread can outlive main().
Queue &queue()
{
    static auto &instance = *new Queue;
    return instance;
}

// How many colours a picture in an .ico file had. The number of bits is in its
// own header, or else in the directory of the file, which has 16 bytes for each.
int icoBits(QByteArrayView file, qsizetype index)
{
    const auto number = [&](qsizetype at, int size) {
        quint32 value = 0;
        for (int i = 0; at + size <= file.size() && i < size; ++i)
            value |= quint32(uchar(file[at + i])) << (8 * i);
        return value;
    };
    const auto entry = 6 + 16 * index;
    const qsizetype picture = number(entry + 12, 4);
    const int own = number(picture, 4) == 0x474e5089 ? 0 : int(number(picture + 14, 2)); // PNG has none.
    return own ? own : int(number(entry + 6, 2));
}

// The best one for this many pixels, by the rules of QIcon.
QImage choose(QImageReader &reader, QByteArrayView file, int side)
{
    struct Found { QImage image; int bits; };
    std::vector<Found> all;
    const bool ico = reader.format() == "ico";
    qsizetype index = 0;
    do {
        // What QPixmap keeps. Before scaling, or half transparent edges get
        // other colours than from QIcon (#740).
        auto image = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const int bits = ico ? icoBits(file, index) : 0;
        ++index;
        if (image.isNull())
            continue; // A damaged one. The next can be fine.
        // Old .ico files have each size several times. The most colours win (#741).
        const auto same = std::ranges::find_if(all, [&](const Found &other) { return ico && other.image.size() == image.size(); });
        if (same == all.end())
            all.push_back({std::move(image), bits});
        else if (bits > same->bits)
            *same = {std::move(image), bits};
    } while (!reader.supportsAnimation() && reader.jumpToNextImage());
    // By area: the smallest that's large enough, else the largest (#744).
    const auto area = [](const QImage &image) { return qint64(image.width()) * image.height(); };
    const auto wanted = qint64(side) * side;
    QImage best;
    for (auto &found : all) {
        const auto now = area(found.image), before = area(best);
        if (best.isNull() || (std::min(now, before) >= wanted ? now <= before : now >= before))
            best = std::move(found.image);
    }
    return best;
}

struct Picture {
    QImage image;
    QSize size; // Before scaling.
};
Picture picture(const QString &path, int side)
{
    // Only regular files of limited size.
    auto bytes = Evidence().readAll(path, IconFiles::MostBytes);
    if (!bytes)
        return {};
    QBuffer buffer(&*bytes);
    buffer.open(QIODevice::ReadOnly);
    // Like QIcon, by what's in it. The ending can be wrong (#739). It only helps
    // with SVG files that don't begin like one.
    QImageReader reader(&buffer);
    if (!reader.canRead())
        reader.setFormat(QFileInfo(path).suffix().toLower().toLatin1());
    const QSize box(side, side);
    if (reader.format().startsWith("svg")) {
        reader.setScaledSize(reader.size().scaled(box, Qt::KeepAspectRatio)); // Drawn at any size.
        const auto image = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        return {image, image.size()};
    }
    auto image = choose(reader, *bytes, side);
    const auto size = image.size();
    if (size.width() > side || size.height() > side) // Never enlarged.
        image = image.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return {image, size};
}

// If icon.png is too small for this scale, or can't be read, QIcon takes a larger
// icon@2x.png. It needs both, because the first one says how large the icon is
// meant to be (#745). The one for this scale comes first. Without it the largest
// up to the scale of any screen, so that nothing is enlarged needlessly.
QList<QImage> pictures(const QString &path, int size, qreal scale, qreal screens)
{
    const int side = qRound(size * scale); // Pixels like Qt: rounded, not up.
    const auto normal = picture(path, side);
    const auto largest = [](QSize pixels) { return std::max(pixels.width(), pixels.height()); };
    const int has = std::max(largest(normal.size), 0); // Nothing: 0.
    const int own = std::min(int(std::ceil(scale)), 9), most = std::min(int(std::ceil(std::max(scale, screens))), 9);
    // Scaled once, so to the size of the icon if that's smaller than the column.
    const int wanted = has > 0 ? std::min(side, qRound(has * scale)) : side;
    const bool needed = has == 0 || (scale > 1 && has < side);
    if (needed && qEnvironmentVariableIsEmpty("QT_HIGHDPI_DISABLE_2X_IMAGE_LOADING")) {
        const auto name = QFileInfo(path).fileName();
        const auto dot = name.lastIndexOf(u'.');
        const auto end = path.size() - (dot < 0 ? 0 : name.size() - dot);
        QList<int> order;
        if (own > 1)
            order << own;
        for (int n = most; n > 1; --n) {
            if (n != own)
                order << n;
        }
        for (const int n : order) {
            auto larger = picture(QString(path).insert(end, u"@%1x"_s.arg(n)), wanted);
            if (largest(larger.size) <= has)
                continue;
            larger.image.setDevicePixelRatio(n);
            return has > 0 ? QList{normal.image, larger.image} : QList{larger.image};
        }
    }
    return has > 0 ? QList{normal.image} : QList<QImage>();
}
}

IconFiles::IconFiles(int size, Loaded loaded) : m_size(size), m_loaded(std::move(loaded)) {}

IconFiles::~IconFiles()
{
    auto &all = queue();
    const std::scoped_lock lock(all.mutex);
    std::erase_if(all.waiting, [this](const Job &job) { return job.owner == this; });
    if (all.current == this)
        all.current = nullptr;
}

void IconFiles::load(const QString &path)
{
    auto &all = queue();
    const std::scoped_lock lock(all.mutex);
    const Job job{this, path, m_size, m_scale, qApp->devicePixelRatio(), ++m_requests};
    m_wanted.insert(path, job.request);
    const auto same = std::ranges::find_if(all.waiting, [&](const Job &other) { return other.owner == this && other.path == path; });
    if (same != all.waiting.end())
        *same = job;
    else
        all.waiting.push_back(job);
    if (!all.running)
        all.running = Detached::start("ptm-icons", run); // Or with the next one.
}

void IconFiles::forget(const QString &path)
{
    if (!m_wanted.remove(path))
        return;
    auto &all = queue();
    const std::scoped_lock lock(all.mutex);
    std::erase_if(all.waiting, [&](const Job &job) { return job.owner == this && job.path == path; });
}

void IconFiles::run()
{
    auto &all = queue();
    for (;;) {
        Job job;
        {
            const std::scoped_lock lock(all.mutex);
            if (all.waiting.empty()) {
                all.running = false;
                return;
            }
            job = std::move(all.waiting.front());
            all.waiting.pop_front();
            all.current = job.owner;
        }
        auto images = pictures(job.path, job.size, job.scale, job.screens);
        const std::scoped_lock lock(all.mutex);
        // Its destructor needs the lock first, so it's still there.
        if (auto *owner = std::exchange(all.current, nullptr)) {
            QMetaObject::invokeMethod(owner, [owner, job, images = std::move(images)] {
                owner->arrived(job.path, job.request, images);
            }, Qt::QueuedConnection);
        }
    }
}

void IconFiles::arrived(const QString &path, quint64 request, const QList<QImage> &images)
{
    if (m_wanted.value(path) != request)
        return;
    m_wanted.remove(path);
    QIcon icon;
    for (const auto &image : images)
        icon.addPixmap(QPixmap::fromImage(image));
    if (!icon.isNull())
        m_loaded(path, icon);
}
}
