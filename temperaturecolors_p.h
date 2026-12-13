// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <KColorScheme>
#include <QPalette>
#include <algorithm>
#include <array>
#include <cmath>

namespace About
{
inline constexpr std::array temperatureGroups = {QPalette::Active, QPalette::Inactive, QPalette::Disabled};

inline double relativeLuminance(QColor color)
{
    const auto linear = [](double c) {
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

inline double contrastRatio(double a, double b)
{
    a += 0.05;
    b += 0.05;
    return std::max(a, b) / std::min(a, b);
}

inline QColor contrastingTemperatureText(QColor color, QColor normal, QColor background, bool disabled)
{
    constexpr double minimum = 4.5;
    const double bg = relativeLuminance(background);
    const auto contrast = [bg](QColor candidate) { return contrastRatio(relativeLuminance(candidate), bg); };
    const double normalRatio = contrast(normal);
    const double target = disabled ? std::min(minimum, normalRatio) : minimum;
    const double ratio = contrast(color);
    const bool reduce = disabled && ratio > target;
    if (!reduce && ratio >= target)
        return color;

    QColor end = normal;
    if (reduce)
        end = background;
    else if (!disabled && normalRatio < minimum)
        end = contrastRatio(0, bg) > contrastRatio(1, bg) ? Qt::black : Qt::white;

    QColor previous = color;
    for (int step = 1; step <= 100; ++step) {
        const double fraction = step / 100.0;
        const auto mix = [fraction](int from, int to) { return qRound(from + fraction * (to - from)); };
        const QColor candidate(mix(color.red(), end.red()), mix(color.green(), end.green()), mix(color.blue(), end.blue()));
        const double current = contrast(candidate);
        if (reduce ? current <= target : current >= target)
            return disabled && current > target ? previous : candidate;
        previous = candidate;
    }
    return end;
}

using TemperatureColors = std::array<std::array<QColor, 2>, QPalette::NColorGroups>;

inline TemperatureColors temperatureColors(const QPalette &palette, KColorScheme::ColorSet set,
                                    QPalette::ColorRole text, QPalette::ColorRole background)
{
    TemperatureColors colors;
    for (const auto group : temperatureGroups) {
        const KColorScheme scheme(group, set);
        const auto normal = palette.color(group, text);
        const auto bg = palette.color(group, background);
        const bool disabled = group == QPalette::Disabled;
        colors[group] = {
            contrastingTemperatureText(scheme.foreground(KColorScheme::NeutralText).color(), normal, bg, disabled),
            contrastingTemperatureText(scheme.foreground(KColorScheme::NegativeText).color(), normal, bg, disabled),
        };
    }
    return colors;
}

}
