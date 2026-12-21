// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpuhelper.h"
#include <QFileInfo>
#include <QProcess>
#include <QTimer>
#include <utility>
#include <QSet>
#include <charconv>
#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
QString findGpuHelper(const SystemPaths &paths, bool xe, QString custom, QString architecture)
{
    if (custom.isNull())
        custom = QString::fromUtf8(PTM_KDE_LIBEXECDIR);
    if (architecture.isNull())
        architecture = QString::fromUtf8(PTM_LIBRARY_ARCH);
    const auto multi = architecture.isEmpty() ? QString() : u"/usr/lib/"_s + architecture + u"/libexec"_s;
    for (const auto &dir : {custom, u"/usr/lib"_s, u"/usr/libexec"_s, multi, u"/usr/lib64/libexec"_s}) {
        if (!dir.startsWith(u'/'))
            continue;
        const auto name = xe ? u"/ksystemstats_xe_helper"_s : u"/ksystemstats_intel_helper"_s;
        auto relative = dir + name;
        while (relative.startsWith(u'/'))
            relative.remove(0, 1);
        const QFileInfo file(paths.path(relative));
        if (file.isFile() && file.isExecutable())
            return file.absoluteFilePath();
    }
    return {};
}

static bool number(QByteArrayView text, quint64 &value)
{
    if (text.isEmpty())
        return false;
    const auto result = std::from_chars(text.begin(), text.end(), value);
    return result.ec == std::errc{} && result.ptr == text.end();
}

bool HelperStream::line(QByteArrayView text)
{
    if (xe && text.isEmpty() && !totals.received && !bad) {
        totals.received = true;
        return true;
    }
    auto next = totals.latest;
    const auto split = text.indexOf('|');
    quint64 time = 0;
    if (xe && split != 0)
        return false;
    if (!xe && (split <= 0 || !number(text.first(split), time)
        || (totals.received && time <= next.render.base)))
        return false;

    QSet<QByteArrayView> names;
    text = text.sliced(split + 1);
    while (true) {
        const auto end = text.indexOf('|');
        if (end <= 0)
            return false;
        const auto name = text.first(end);
        if (names.contains(name))
            return false;
        names.insert(name);
        text = text.sliced(end + 1);
        const auto delimiter = text.indexOf('|');
        quint64 value;
        if (!number(delimiter < 0 ? text : text.first(delimiter), value))
            return false;
        if (name == "Render" || name == "Video") {
            auto &engine = name == "Render" ? next.render : next.video;
            if (xe) {
                if (value > 100 || engine.base > UINT64_MAX - 100)
                    return false;
                engine.value += value;
                engine.base += 100;
            } else {
                if (value < engine.value)
                    return false;
                engine = {value, time};
            }
        }
        if (delimiter < 0)
            break;
        text = text.sliced(delimiter + 1);
    }
    const bool render = names.contains("Render");
    if (!xe && (!render || !names.contains("Video")))
        return false;
    if (!xe && !totals.received)
        totals.first = next;
    totals.latest = next;
    totals.received = true;
    return render; // Valid xe video without Render still advances the failure streak.
}

bool HelperStream::append(QByteArrayView bytes)
{
    if (bytes.size() > 65536)
        return false;
    pending.append(bytes);
    QByteArrayView rest(pending);
    for (;;) {
        const auto end = rest.indexOf('\n');
        if (end < 0)
            break;
        if (end > 4096)
            return false;
        bad = line(rest.first(end)) ? 0 : bad + 1;
        if (bad >= 3)
            return false;
        rest = rest.sliced(end + 1);
    }
    pending.remove(0, pending.size() - rest.size());
    return pending.size() <= 4096;
}

void GpuHelper::start(const QString &path, const GpuInfo &card)
{
    if (current)
        return;
    stream = {};
    stream.totals.start = ++serial;
    stream.xe = card.driver == u"xe";
    overdue = false;
    lastLine.start();
    auto *p = current = new QProcess(this);
    // QProcess would wake the app for every line, so use our own pipe.
    int ends[2];
    if (::pipe2(ends, O_CLOEXEC) != 0) {
        QMetaObject::invokeMethod(p, [this, p] { fail(p); p->deleteLater(); }, Qt::QueuedConnection);
        return;
    }
    output = ends[0];
    ::fcntl(output, F_SETFL, O_NONBLOCK); // Not the helper's end.
    connect(p, &QProcess::finished, this, [this, p] { fail(p); p->deleteLater(); });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            fail(p);
            p->deleteLater();
        }
    });
    p->setStandardInputFile(QProcess::nullDevice());
    p->setStandardOutputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    p->setChildProcessModifier([end = ends[1]] { ::dup2(end, STDOUT_FILENO); });
    p->setUnixProcessParameters(QProcess::UnixProcessFlag::ResetSignalHandlers
                                | QProcess::UnixProcessFlag::UseVFork);
    p->start(path, {card.pciAddress});
    ::close(ends[1]);
}

// One line a second is normal. At the 5 s rate a reading can come after 85%
// of that (AboutWindow::due()), and the first one without a line must count
// as late. Two readings at 2 s must not.
static constexpr int LineLimit = 4200;

HelperTotals GpuHelper::totals()
{
    if (!current)
        return {};
    read();
    if (output >= 0 && !overdue && lastLine.hasExpired(LineLimit)) {
        // The app and the helper may both have been stopped for a while.
        // Give the helper one more second to write.
        overdue = true;
        QTimer::singleShot(1000, Qt::PreciseTimer, current, [this, p = current] {
            if (current != p)
                return;
            read();
            overdue = false;
            if (lastLine.hasExpired(LineLimit))
                fail(p);
        });
    }
    return stream.totals;
}

void GpuHelper::read()
{
    char buffer[4096];
    // At most a full pipe. Anything more waits for the next call.
    for (int i = 0; i < 16 && output >= 0; ++i) {
        const auto size = ::read(output, buffer, sizeof(buffer));
        if (size <= 0)
            return;
        const QByteArrayView data(buffer, size);
        if (!stream.append(data)) {
            closeOutput();
            // The caller is preparing a sample, so report it afterwards.
            QMetaObject::invokeMethod(current, [this, p = current] { fail(p); }, Qt::QueuedConnection);
            return;
        }
        if (data.contains('\n'))
            lastLine.start();
        if (size < qsizetype(sizeof(buffer)))
            return;
    }
}

void GpuHelper::closeOutput()
{
    if (output >= 0)
        ::close(std::exchange(output, -1));
}

void GpuHelper::fail(QProcess *p)
{
    if (current == p) {
        stop();
        Q_EMIT failed();
    }
}

void GpuHelper::stop()
{
    auto *p = std::exchange(current, nullptr);
    closeOutput(); // A retiring helper that still writes ends with SIGPIPE.
    if (!p || p->state() == QProcess::NotRunning)
        return;
    if (p->state() == QProcess::Starting)
        connect(p, &QProcess::started, p, &QProcess::terminate);
    else
        p->terminate();
    QTimer::singleShot(1000, Qt::PreciseTimer, p, &QProcess::kill);
}

GpuHelper::~GpuHelper()
{
    finishAll({this});
}

void GpuHelper::finishAll(const QList<GpuHelper *> &helpers)
{
    QList<QProcess *> children;
    for (auto *helper : helpers) {
        helper->stop();
        children.append(helper->findChildren<QProcess *>());
    }
    for (bool force : {false, true}) {
        QDeadlineTimer deadline(1000, Qt::PreciseTimer);
        if (force)
            for (auto *p : children)
                if (p->state() != QProcess::NotRunning)
                    p->kill();
        for (auto *p : children)
            if (p->state() != QProcess::NotRunning)
                p->waitForFinished(int(deadline.remainingTime()));
    }
    for (auto *p : children)
        if (p->state() != QProcess::NotRunning) {
            // Never enter QProcess's blocking destructor on timeout.
            p->setParent(nullptr);
            connect(p, &QProcess::finished, p, &QObject::deleteLater);
        }
}
}
