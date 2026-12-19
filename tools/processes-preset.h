// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/aboutwindow.h"
#include "processes/procpage.h"

#include <QTimer>

namespace About::Mockup
{
struct ProcessPreview {
    static ProcessPage *open(AboutWindow &window)
    {
        window.selectPage(AboutWindow::Page::Processes);
        return window.m_processPage;
    }

    static void freeze(AboutWindow &window)
    {
        window.m_timer->stop();
        window.m_stop.request_stop();
        window.m_watcher.disconnect(&window);
    }

    static QList<ProcessRow> rows(int count)
    {
        using namespace Qt::StringLiterals;
        const QList<ProcessRow> examples{
            {{1008, 1008}, u"atlas-indexer"_s, u"/opt/atlas/bin/atlas-indexer"_s, 'R', 12, 1.7,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 346915}, u"atlas"_s, u"Atlas Library"_s, u"system-search"_s},
            {{1081, 1081}, u"copper-auth"_s, {}, 'S', 2, 0.0,
                {ProcessMemorySource::Rss, ProcessMemoryReason::AccessDenied, 126362}, {}, {}, {}},
            {{2320, 2320}, u"finch-legacy-helper"_s, {}, 'Z', 1, {},
                {ProcessMemorySource::Hidden, ProcessMemoryReason::NoAddressSpace, 0}, {}, {}, {}},
            {{4192, 4192}, u"harbour-document-background-sync-worker"_s, u"/opt/harbour/bin/harbour-sync"_s, 'D', 4, 0.3,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 2293760}, u"harbour"_s,
                u"Harbour Document Workspace"_s, u"folder-documents"_s},
            {{5514, 5514}, u"kite-broker"_s, u"/opt/kite/bin/kite-broker"_s, 't', 7, 0.0,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 21}, {}, {}, {}},
            {{6871, 6871}, u"maple-previewer"_s, u"/opt/maple/bin/maple-previewer"_s, 'T', 9, 0.0,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 78541}, u"maple"_s, u"Maple Preview"_s, u"image-x-generic"_s},
            {{8143, 8143}, u"quartz-mixer"_s, u"/opt/quartz/bin/quartz-mixer"_s, 'S', 18, 0.5,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 29358}, u"quartz"_s, u"Quartz Studio"_s, u"multimedia-volume-control"_s},
            {{8645, 8645}, u"robin-sync"_s, u"/opt/robin/bin/robin-sync"_s, 'I', 3, 0.0,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 59318}, {}, {}, {}},
            {{9013, 9013}, u"spruce-proxy"_s, u"/opt/spruce/bin/spruce-proxy"_s, 'P', 5, 0.0,
                {ProcessMemorySource::Pss, ProcessMemoryReason::None, 15877}, {}, {}, {}},
        };
        auto result = examples.mid(0, count);
        for (int i = int(result.size()); i < count; ++i) {
            auto row = examples.at(i % examples.size());
            row.identity = {uint(10000 + i), quint64(10000 + i)};
            row.memory.kib += 123 * (i % 10);
            row.name += u'-' + QString::number(i);
            result.append(std::move(row));
        }
        return result;
    }
};
}
