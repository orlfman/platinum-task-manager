// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/screenshot.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDBusVirtualObject>
#include <QImage>
#include <QSocketNotifier>
#include <QUuid>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ScreenshotFixture
{
using namespace Qt::StringLiterals;

inline bool privateBus()
{
    const auto dir = qgetenv("PTM_TEST_BUS_DIR");
    return !dir.isEmpty() && qgetenv("DBUS_SESSION_BUS_ADDRESS").startsWith("unix:path=" + dir + '/');
}

struct ReadTrace {
    std::atomic<ino_t> pipe = 0;
    std::atomic<qsizetype> bytes = 0;
};

class FakeKWin final : public QDBusVirtualObject
{
public:
    enum class Stream { Complete, Short, Long, Stall, CaptureTimeout, IdentityTimeout };
    const QString id = u"{7582bd5e-e7a5-4fb5-b5f9-ea8064f25fd3}"_s;
    const QString busName = u"ptm-fake-kwin-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDBusConnection bus = privateBus()
        ? QDBusConnection::connectToBus(QDBusConnection::SessionBus, busName)
        : QDBusConnection(busName);

    FakeKWin() = default;
    ~FakeKWin() override
    {
        reset();
        QDBusConnection::disconnectFromBus(busName);
    }

    bool bind(const About::Screenshot::Source &source)
    {
        return bus.isConnected() && bus.registerService(source.captureService)
            && bus.registerService(source.windowService)
            && bus.registerVirtualObject(source.capturePath, this)
            && bus.registerVirtualObject(source.windowPath, this);
    }

    void prepare(const QSize &client, double scale, const QString &title, const About::Screenshot::Source &source,
                 bool padded = false)
    {
        reset();
        expected = QImage(client * scale + QSize(24, 54), QImage::Format_RGBA8888_Premultiplied);
        expected.fill(QColor(0, 0, 0, 62));
        for (int y = 6; y < expected.height() - 6; ++y) {
            for (int x = 6; x < expected.width() - 6; ++x)
                expected.setPixelColor(x, y, y < 43 ? QColor(23, 61, 118) : QColor(224, 162, 48));
        }
        const auto stride = expected.bytesPerLine() + (padded ? 12 : 0);
        payload.reserve(stride * expected.height() + 1);
        for (int y = 0; y < expected.height(); ++y) {
            payload.append(reinterpret_cast<const char *>(expected.constScanLine(y)), expected.bytesPerLine());
            if (padded)
                payload.append(12, '\x7f');
        }
        metadata = {{u"type"_s, u"raw"_s}, {u"width"_s, uint(expected.width())}, {u"height"_s, uint(expected.height())},
                    {u"stride"_s, uint(stride)}, {u"scale"_s, scale}, {u"format"_s, uint(expected.format())},
                    {u"windowId"_s, id}};
        identity = {{u"pid"_s, source.pid}, {u"desktopFile"_s, source.desktopId}, {u"hasTransientParent"_s, false},
                    {u"type"_s, 0}, {u"caption"_s, title}};
    }

    void reset()
    {
        closeWriter();
        expected = {};
        payload.clear();
        metadata.clear();
        identity.clear();
        options.clear();
        windowId.clear();
        error.clear();
        onCapture = {};
        stream = Stream::Complete;
        captureCalls = 0;
        infoCalls = 0;
        sent = 0;
        closedByReader = false;
        trace.pipe = 0;
        trace.bytes = 0;
    }

    bool readerClosed() const
    {
        pollfd output{m_writer.fileDescriptor(), POLLOUT, 0};
        return closedByReader || (m_writer.isValid() && ::poll(&output, 1, 0) == 1 && (output.revents & POLLERR));
    }

    QImage expected;
    QVariantMap metadata, identity, options;
    QString windowId, error;
    QByteArray payload;
    Stream stream = Stream::Complete;
    std::function<void()> onCapture;
    int captureCalls = 0, infoCalls = 0;
    qsizetype sent = 0;
    bool closedByReader = false;
    ReadTrace trace;

private:
    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        const auto args = message.arguments();
        if (message.interface() == u"org.kde.KWin" && message.member() == u"getWindowInfo" && args.size() == 1) {
            ++infoCalls;
            windowId = args.front().toString();
            if (stream != Stream::IdentityTimeout)
                connection.send(message.createReply(QVariant::fromValue(identity)));
            return true;
        }
        if (message.interface() != u"org.kde.KWin.ScreenShot2" || message.member() != u"CaptureActiveWindow"
            || args.size() != 2)
            return false;
        ++captureCalls;
        if (onCapture)
            onCapture();
        options = qdbus_cast<QVariantMap>(args.front());
        m_writer = qvariant_cast<QDBusUnixFileDescriptor>(args.back());
        if (!m_writer.isValid())
            return false;
        struct stat info{};
        if (::fstat(m_writer.fileDescriptor(), &info) != 0 || ::fcntl(m_writer.fileDescriptor(), F_SETFL, O_NONBLOCK) != 0)
            return false;
        trace.pipe = info.st_ino;
        if (!error.isEmpty()) {
            closeWriter();
            connection.send(message.createErrorReply(error, u"test error"_s));
            return true;
        }
        if (stream == Stream::Short)
            payload.chop(1);
        if (stream == Stream::Long)
            payload.append('\0');

        // Prime the pipe before replying. A premature read can consume these
        // decoy bytes even when the window ultimately fails verification.
        pump(16);
        if (stream != Stream::CaptureTimeout)
            connection.send(message.createReply(QVariant::fromValue(metadata)));
        if (m_writer.isValid() && stream != Stream::Stall && stream != Stream::CaptureTimeout) {
            m_notifier = std::make_unique<QSocketNotifier>(m_writer.fileDescriptor(), QSocketNotifier::Write);
            connect(m_notifier.get(), &QSocketNotifier::activated, this, [this] { pump(payload.size() - sent); });
        }
        return true;
    }

    void pump(qsizetype count)
    {
        if (readerClosed()) {
            closedByReader = true;
            closeWriter();
            return;
        }
        const auto result = ::write(m_writer.fileDescriptor(), payload.constData() + sent, std::min(count, payload.size() - sent));
        if (result > 0)
            sent += result;
        if (result < 0 && errno == EPIPE)
            closedByReader = true;
        if (sent == payload.size() || (result < 0 && errno != EINTR && errno != EAGAIN))
            closeWriter();
    }

    void closeWriter()
    {
        if (m_notifier) {
            m_notifier->setEnabled(false);
            m_notifier.release()->deleteLater();
        }
        m_writer = {};
    }

    QDBusUnixFileDescriptor m_writer;
    std::unique_ptr<QSocketNotifier> m_notifier;
};
}
