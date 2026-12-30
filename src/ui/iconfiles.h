// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QIcon>
#include <QImage>
#include <QObject>

#include <functional>
#include <utility>

namespace About
{
// Icons that a menu entry names with their full path. The file can be on a
// drive that doesn't answer, so it's read, decoded and scaled on one thread for
// both pages, one after another. Until then, and if that fails, the page shows
// something else. Icons by name stay with Qt.
class IconFiles final : public QObject
{
public:
    static constexpr qsizetype MostBytes = 4 << 20;
    using Loaded = std::function<void(const QString &path, const QIcon &icon)>;

    // Size: of the icon in the table. Loaded is only called when there is one.
    IconFiles(int size, Loaded loaded);
    ~IconFiles() override;
    static bool isFile(const QString &name) { return name.startsWith(u'/'); }

    // Always reads it anew. A picture that is still on its way doesn't count then.
    void load(const QString &path);
    // No row has it any more. Another app can use the same path later.
    void forget(const QString &path);
    // Of the screen. Another one loads the files among the names of these icons
    // again. The old pictures can stay until then.
    template<class Icons> void setScale(qreal scale, const Icons &icons)
    {
        if (std::exchange(m_scale, scale) == scale)
            return;
        for (auto icon = icons.cbegin(); icon != icons.cend(); ++icon) {
            if (isFile(icon.key()))
                load(icon.key());
        }
    }

private:
    static void run();
    void arrived(const QString &path, quint64 request, const QList<QImage> &images);
    const int m_size;
    qreal m_scale = 1;
    const Loaded m_loaded;
    quint64 m_requests = 0;
    QHash<QString, quint64> m_wanted; // The last request for each path that hasn't arrived.
};
}
