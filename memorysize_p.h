// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLocale>
#include <QObject>

namespace About
{
enum class MemorySizeStyle { Applications, Graph, Installed };

inline QString readableSize(quint64 kib, const QLocale &locale = QLocale(),
                            MemorySizeStyle style = MemorySizeStyle::Applications)
{
    constexpr quint64 kibPerGiB = 1024 * 1024;
    if (style != MemorySizeStyle::Applications && kib < 52) {
        if (kib == 0)
            return QObject::tr("0 MB");
        return QObject::tr("< %1 MB").arg(locale.toString(0.1, 'f', 1));
    }
    // Switch units when the one-decimal megabyte value would round to 1024.0.
    const bool gigabytes = kib >= kibPerGiB - 51;
    const double divisor = gigabytes ? 1024.0 * 1024 : 1024.0;
    const int decimals = style == MemorySizeStyle::Installed && kib % kibPerGiB == 0 ? 0 : 1;
    return gigabytes
        ? QObject::tr("%1 GB").arg(locale.toString(kib / divisor, 'f', decimals))
        : QObject::tr("%1 MB").arg(locale.toString(kib / divisor, 'f', decimals));
}
}
