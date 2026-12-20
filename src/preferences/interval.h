// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QCoreApplication>
#include <array>

namespace About
{
enum class UpdateInterval { Inherit = -1, Paused = 0, HalfSecond = 500, OneSecond = 1000, TwoSeconds = 2000, FiveSeconds = 5000 };

inline constexpr std::array UpdateRates{UpdateInterval::HalfSecond, UpdateInterval::OneSecond,
                                        UpdateInterval::TwoSeconds, UpdateInterval::FiveSeconds};

inline QString intervalText(UpdateInterval rate)
{
    switch (rate) {
    case UpdateInterval::HalfSecond: return QCoreApplication::translate("AboutWindow", "0.5 seconds");
    case UpdateInterval::OneSecond: return QCoreApplication::translate("AboutWindow", "1 second");
    case UpdateInterval::TwoSeconds: return QCoreApplication::translate("AboutWindow", "2 seconds");
    case UpdateInterval::FiveSeconds: return QCoreApplication::translate("AboutWindow", "5 seconds");
    default: return {};
    }
}
}
