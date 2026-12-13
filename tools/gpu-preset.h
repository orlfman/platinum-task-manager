// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "aboutwindow.h"
#include "gpupage.h"
#include <QTimer>
#include <cmath>

namespace About::Mockup
{
struct GpuPreview
{
    static GpuPage *open(AboutWindow &window)
    {
        window.selectPage(AboutWindow::Page::Gpu);
        window.m_timer->stop();
        return window.m_gpuPage;
    }

    static GpuSnapshot sample(int i, QStringView preset = {})
    {
        using V = GpuValueState;
        GpuSnapshot s;
        s.index = 0;
        s.time.boottime = std::chrono::milliseconds(120000 + 499 * i);
        s.state = GpuState::Active;
        s.driver = QStringLiteral("amdgpu");
        const bool encoding = preset == u"encoding";
        const int noise = (i * 37 % 17);
        auto set = [](auto &v, auto n) { v.state = V::Fresh; v.value = n; };
        set(s.usagePercent, encoding ? 7 + noise / 3 : 79 + noise + int(5 * std::sin(i * .1)));
        set(s.videoPercent, encoding ? 100 - noise / 5 : noise / 4);
        set(s.dedicatedTotal, 16304ULL << 20);
        set(s.dedicatedUsed, (encoding ? 2300ULL : 9410ULL) * (1 << 20) + (i / 40 * 150ULL + noise) * (1 << 20));
        set(s.sharedUsed, 311ULL << 20);
        set(s.powerUw, encoding ? 48000000 : 261000000);
        set(s.limitUw, 304000000);
        set(s.gpuHz, encoding ? 1240000000 : 2845000000ULL);
        set(s.memoryHz, 1249000000);
        set(s.fanRpm, encoding ? 0 : 1193);
        set(s.edge, encoding ? 44 : 65);
        set(s.junction, encoding ? 52 : 83);
        set(s.memory, encoding ? 50 : 72);
        if (preset == u"no-video")
            s.videoPercent.state = V::Absent;
        if (preset == u"no-fan")
            s.fanRpm.state = s.junction.state = V::Absent;
        if (preset == u"failed") {
            s.videoPercent.state = s.powerUw.state = V::Failed;
            s.videoPercent.failure = s.powerUw.failure = {GpuError::Denied};
        }
        if (preset == u"asleep" && i >= 165) {
            s.state = GpuState::Asleep;
            s.usagePercent.value = s.videoPercent.value = 0;
            s.dedicatedTotal = s.dedicatedUsed = s.sharedUsed = s.powerUw = s.limitUw = {};
            s.edge = s.memory = s.junction = {};
            s.fanRpm = s.gpuHz = s.memoryHz = {};
        }
        if (preset == u"quiet" && i >= 230) {
            s.usagePercent.value = s.videoPercent.value = 0;
            if (i > 230)
                s.state = GpuState::Quiet;
        }
        return s;
    }

    static void populate(GpuPage &page, QStringView preset = u"gaming")
    {
        QList<GpuInfo> cards;
        const int count = preset == u"none" ? 0 : preset == u"five" ? 5 : preset == u"two" ? 2 : 1;
        for (int i = 0; i < count; ++i) {
            GpuInfo card;
            const bool intel = preset == u"intel" || i == 1;
            card.driver = intel ? QStringLiteral("i915") : QStringLiteral("amdgpu");
            card.name = intel ? QStringLiteral("Intel Graphics (Arrow Lake-S)") : QStringLiteral("AMD Radeon RX 9070 XT");
            cards.append(card);
        }
        page.setCards(cards);
        for (int i = 0; i < GpuHistory::Capacity; ++i)
            page.apply(sample(i, preset), 500);
    }
};
}
