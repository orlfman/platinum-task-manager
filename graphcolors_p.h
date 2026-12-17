// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>

namespace About
{
// The second colour of a two-series graph, derived from the theme's
// accent so it follows any colour scheme: the hue turned by 70°, or a
// lightness shift when the accent is grey or nearly grey and turning
// the hue would change nothing (CPU #49). Used for the CPU page's
// E-cores and the Network page's Send.
inline QColor secondaryGraphColor(QColor accent)
{
    if (accent.hslSaturation() < 28)
        return QColor::fromHsl(accent.hslHue(), accent.hslSaturation(),
                               accent.lightness() < 128 ? accent.lightness() + 72 : accent.lightness() - 72);
    return QColor::fromHsl((accent.hslHue() + 70) % 360, accent.hslSaturation(), accent.lightness());
}
}
