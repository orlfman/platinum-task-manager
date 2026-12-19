// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gpudata.h"
#include <QObject>

class QProcess;

namespace About
{
QString findGpuHelper(const SystemPaths &paths, bool xe, QString custom = QString(),
                      QString architecture = QString());

struct HelperStream {
    HelperTotals totals;
    QByteArray pending;
    int bad = 0;
    bool xe = false;

    bool append(QByteArrayView bytes);
private:
    bool line(QByteArrayView text);
};

class GpuHelper final : public QObject
{
    Q_OBJECT
public:
    ~GpuHelper() override;
    void start(const QString &path, const GpuInfo &card);
    void stop();
    bool running() const { return current != nullptr; }
    HelperTotals totals() const { return current ? stream.totals : HelperTotals{}; }

Q_SIGNALS:
    void failed();

private:
    QProcess *current = nullptr;
    HelperStream stream;
    quint64 serial = 0;
    void fail(QProcess *process);
};
}
