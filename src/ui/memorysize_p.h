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

struct ByteSize { quint64 bytes; };

inline quint64 sizeUnit(ByteSize size)
{
    constexpr quint64 kib = 1024, mib = kib * 1024, gib = mib * 1024, tib = gib * 1024;
    // Promote when the smaller unit would round to 1024.0.
    if (size.bytes >= tib - gib / 20) return tib;
    if (size.bytes >= gib - mib / 20) return gib;
    if (size.bytes >= mib - kib / 20) return mib;
    return size.bytes >= kib ? kib : 1;
}

inline QString sizeNumber(ByteSize size, quint64 unit, const QLocale &locale)
{
    return unit == 1 ? locale.toString(size.bytes) : locale.toString(size.bytes / double(unit), 'f', 1);
}

inline QString readableSize(ByteSize size, const QLocale &locale = QLocale())
{
    const auto unit = sizeUnit(size);
    const auto number = sizeNumber(size, unit, locale);
    switch (unit) {
    case 1: return QObject::tr("%1 B").arg(number);
    case 1ULL << 10: return QObject::tr("%1 KB").arg(number);
    case 1ULL << 20: return QObject::tr("%1 MB").arg(number);
    case 1ULL << 30: return QObject::tr("%1 GB").arg(number);
    default: return QObject::tr("%1 TB").arg(number);
    }
}
}
