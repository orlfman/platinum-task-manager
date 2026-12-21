// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gpudata.h"
#include <QElapsedTimer>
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
    // At window teardown, wait for all cards and retiring runs together.
    static void finishAll(const QList<GpuHelper *> &helpers);
    void start(const QString &path, const GpuInfo &card);
    void stop();
    bool running() const { return current != nullptr; }
    // Reads what the helper has written since the last call. Call it when a
    // sample is due. The helper's lines never wake the app by themselves.
    HelperTotals totals();

Q_SIGNALS:
    void failed();

private:
    QProcess *current = nullptr;
    HelperStream stream;
    QElapsedTimer lastLine;
    quint64 serial = 0;
    int output = -1; // Read end of the helper's output.
    bool overdue = false;
    void read();
    void closeOutput();
    void fail(QProcess *process);
};
}
