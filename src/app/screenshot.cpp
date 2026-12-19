// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "screenshot.h"

#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QTimer>
#include <QUuid>
#include <QWidget>
#include <QWindow>
#include <QtConcurrentRun>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <fcntl.h>
#include <optional>
#include <poll.h>
#include <stop_token>
#include <unistd.h>
#include <utility>
#include <wayland-client.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace About::Screenshot
{
namespace
{
constexpr auto CaptureInterface = u"org.kde.KWin.ScreenShot2";
constexpr auto WindowInterface = u"org.kde.KWin";
constexpr int MaxDimension = 16384;
constexpr quint64 MaxBytes = 256 * 1024 * 1024;
constexpr auto ReadSlice = 25ms;
constexpr int FrameTimeoutMs = 250;

class Fd
{
public:
    explicit Fd(int fd = -1) : m_fd(fd) {}
    Fd(Fd &&other) noexcept : m_fd(other.release()) {}
    ~Fd() { reset(); }
    int get() const { return m_fd; }
    int release() { return std::exchange(m_fd, -1); }
    void reset()
    {
        if (m_fd >= 0)
            ::close(release());
    }
private:
    int m_fd;
};

struct ImageInfo {
    QImage::Format format;
    int width, height;
    quint32 stride;
    double scale;
};

std::optional<ImageInfo> imageInfo(const QVariantMap &data, QSize client, double dpr)
{
    const auto type = data.value(u"type"_s);
    const auto format = data.value(u"format"_s);
    const auto width = data.value(u"width"_s);
    const auto height = data.value(u"height"_s);
    const auto stride = data.value(u"stride"_s);
    const auto scale = data.value(u"scale"_s);
    if (type.metaType().id() != QMetaType::QString || type.toString() != u"raw"
        || format.metaType().id() != QMetaType::UInt || width.metaType().id() != QMetaType::UInt
        || height.metaType().id() != QMetaType::UInt || stride.metaType().id() != QMetaType::UInt
        || scale.metaType().id() != QMetaType::Double)
        return {};
    switch (format.toUInt()) {
    case QImage::Format_RGBA8888_Premultiplied:
    case QImage::Format_RGBA8888:
    case QImage::Format_RGBX8888:
    case QImage::Format_ARGB32_Premultiplied:
    case QImage::Format_ARGB32:
    case QImage::Format_RGB32:
        break;
    default:
        return {};
    }
    const auto w = width.toUInt(), h = height.toUInt(), row = stride.toUInt();
    const auto ratio = scale.toDouble();
    if (!w || !h || w > MaxDimension || h > MaxDimension || row < 4 * w
        || quint64(row) * h > MaxBytes || !std::isfinite(ratio) || ratio <= 0
        || std::abs(ratio - dpr) > 1.0 / 120.0
        || w + 2 < client.width() * ratio || h + 2 < client.height() * ratio)
        return {};
    return ImageInfo{static_cast<QImage::Format>(format.toUInt()), int(w), int(h), row, ratio};
}

bool verifyWindow(const Source &source, const QString &peer, const QString &id, const QString &title,
                  std::stop_token stop)
{
    if (stop.stop_requested() || QUuid::fromString(id).isNull())
        return false;
    auto message = QDBusMessage::createMethodCall(peer, source.windowPath,
        QString(WindowInterface), u"getWindowInfo"_s);
    message.setAutoStartService(false);
    message << id;
    QDBusPendingCallWatcher watcher(source.bus.asyncCall(message, source.identityTimeoutMs));
    QEventLoop loop;
    QObject::connect(&watcher, &QDBusPendingCallWatcher::finished, &loop, &QEventLoop::quit);
    const std::stop_callback cancel(stop, [&loop] {
        QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
    });
    if (!watcher.isFinished() && !stop.stop_requested())
        loop.exec();

    const QDBusPendingReply<QVariantMap> reply = watcher;
    if (stop.stop_requested() || !reply.isValid())
        return false;
    const auto info = reply.value();
    const auto pid = info.value(u"pid"_s);
    const auto desktop = info.value(u"desktopFile"_s);
    const auto transient = info.value(u"hasTransientParent"_s);
    const auto type = info.value(u"type"_s);
    const auto caption = info.value(u"caption"_s);
    // NET::Normal is 0. A missing field must never match by conversion.
    return pid.metaType().id() == QMetaType::Int && pid.toInt() == source.pid
        && desktop.metaType().id() == QMetaType::QString && desktop.toString() == source.desktopId
        && transient.metaType().id() == QMetaType::Bool && !transient.toBool()
        && type.metaType().id() == QMetaType::Int && type.toInt() == 0
        && caption.metaType().id() == QMetaType::QString && caption.toString() == title;
}

QImage readImage(int fd, const ImageInfo &info, const Source &source, std::stop_token stop)
{
    if (stop.stop_requested())
        return {};
    const auto deadline = source.now() + std::chrono::milliseconds(source.readTimeoutMs);
    // This reader is used for image bytes, row padding and the final EOF
    // check. Every operation shares one deadline, even if data keeps arriving.
    const auto read = [&](void *buffer, size_t size) -> ssize_t {
        while (!stop.stop_requested()) {
            const auto remaining = deadline - source.now();
            if (remaining <= 0ms)
                break;
            pollfd input{fd, POLLIN, 0};
            const int ready = ::poll(&input, 1, int(std::chrono::ceil<std::chrono::milliseconds>(
                std::min(remaining, std::chrono::steady_clock::duration(ReadSlice))).count()));
            if (!ready || (ready < 0 && errno == EINTR))
                continue;
            if (ready < 0 || !(input.revents & (POLLIN | POLLHUP)) || stop.stop_requested())
                break;
            const auto count = ::read(fd, buffer, size);
            if (count >= 0 || (errno != EINTR && errno != EAGAIN))
                return count;
        }
        return -1;
    };
    const auto readExact = [&](uchar *buffer, size_t size) {
        while (size) {
            const auto count = read(buffer, size);
            if (count <= 0)
                return false;
            buffer += count;
            size -= count;
        }
        return true;
    };

    QImage image(info.width, info.height, info.format);
    if (image.isNull())
        return {};
    const auto rowBytes = size_t(image.bytesPerLine());
    if (rowBytes == info.stride) {
        if (!readExact(image.bits(), size_t(image.sizeInBytes())))
            return {};
    } else {
        std::array<uchar, 4096> padding;
        for (int y = 0; y < image.height(); ++y) {
            if (!readExact(image.scanLine(y), rowBytes))
                return {};
            for (auto left = info.stride - rowBytes; left;) {
                const auto count = std::min(left, padding.size());
                if (!readExact(padding.data(), count))
                    return {};
                left -= count;
            }
        }
    }
    uchar excess;
    if (read(&excess, 1) != 0)
        return {};
    image.setDevicePixelRatio(info.scale);
    return image;
}

class Capture final : public QObject
{
public:
    Capture(QWidget &window, QImage fallback, Source source, std::function<void(QImage)> save)
        : m_window(window), m_fallback(std::move(fallback)), m_source(std::move(source)), m_save(std::move(save))
    {
        QTimer::singleShot(0, this, [this] { waitForFrame(); });
    }

    ~Capture() override
    {
        m_stop.request_stop();
        if (m_frameCallback)
            wl_callback_destroy(m_frameCallback);
    }

private:
    void waitForFrame()
    {
        const auto *handle = m_window.windowHandle();
        if (!handle || !handle->isExposed() || !m_window.updatesEnabled()) {
            finish({});
            return;
        }
        // QWidget's raster repaint flushes its backing store. On Wayland
        // fence that commit on the same socket before using the D-Bus socket.
        m_window.repaint();
        if (QGuiApplication::platformName().startsWith(u"wayland")) {
#if QT_CONFIG(wayland)
            if (const auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
                auto *display = wayland->display();
                m_frameCallback = wl_display_sync(display);
                if (m_frameCallback && wl_callback_add_listener(m_frameCallback, &FrameListener, this) == 0
                    && (wl_display_flush(display) >= 0 || errno == EAGAIN)) {
                    QTimer::singleShot(FrameTimeoutMs, this, [this] {
                        if (m_frameCallback) {
                            wl_callback_destroy(std::exchange(m_frameCallback, nullptr));
                            finish({});
                        }
                    });
                    return;
                }
                if (m_frameCallback)
                    wl_callback_destroy(std::exchange(m_frameCallback, nullptr));
            }
#endif
            finish({});
            return;
        }
        // X11 updates the window's drawable during the backing-store flush.
        // Give the compositor a turn to receive the repaint and popup unmap.
        QTimer::singleShot(32ms, this, [this] { request(); });
    }

    static void frameReady(void *data, wl_callback *, uint32_t)
    {
        auto *capture = static_cast<Capture *>(data);
        wl_callback_destroy(std::exchange(capture->m_frameCallback, nullptr));
        capture->request();
    }
    static constexpr wl_callback_listener FrameListener{frameReady};

    bool active() const
    {
        const auto *handle = m_window.windowHandle();
        return m_window.isActiveWindow() && handle && handle->isExposed();
    }

    void request()
    {
        if (!active() || !m_source.bus.isConnected()) {
            finish({});
            return;
        }
        // Pin both methods to the same unique owner. A change of ownership
        // on the session bus cannot pair one process's pipe with another
        // process's window information.
        for (int i = 0; i < 2; ++i) {
            auto query = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s,
                u"org.freedesktop.DBus"_s, u"GetNameOwner"_s);
            query << (i == 0 ? m_source.captureService : m_source.windowService);
            auto *watcher = new QDBusPendingCallWatcher(m_source.bus.asyncCall(query, 250), this);
            connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, i] {
                const QDBusPendingReply<QString> reply = *watcher;
                watcher->deleteLater();
                if (reply.isValid())
                    m_owners[i] = reply.value();
                if (--m_ownersPending == 0) {
                    if (m_owners[0].startsWith(u':') && m_owners[0] == m_owners[1])
                        requestCapture();
                    else
                        finish({});
                }
            });
        }
    }

    void requestCapture()
    {
        if (!active()) {
            finish({});
            return;
        }
        int ends[2];
        if (::pipe2(ends, O_CLOEXEC) < 0) {
            finish({});
            return;
        }
        m_reader = std::make_unique<Fd>(ends[0]);
        Fd writer(ends[1]);
        if (::fcntl(m_reader->get(), F_SETFL, O_NONBLOCK) == -1) {
            finish({});
            return;
        }
        QDBusUnixFileDescriptor passed;
        passed.giveFileDescriptor(writer.release());
        auto message = QDBusMessage::createMethodCall(m_owners[0], m_source.capturePath,
            QString(CaptureInterface), u"CaptureActiveWindow"_s);
        message.setAutoStartService(false);
        message << QVariantMap{{u"include-decoration"_s, true}, {u"include-shadow"_s, true},
                               {u"include-cursor"_s, false}, {u"native-resolution"_s, true}}
                << QVariant::fromValue(passed);
        const auto client = m_window.size();
        const auto title = m_window.windowTitle();
        const auto dpr = m_window.devicePixelRatioF();
        const auto call = m_source.bus.asyncCall(message, m_source.captureTimeoutMs);
        // Qt retains a copy of the sent arguments until the call completes.
        // The bus has duplicated the fd, so release our shared copy now.
        const Fd queuedWriter(passed.takeFileDescriptor());
        auto *watcher = new QDBusPendingCallWatcher(call, this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, client, title, dpr] {
            const QDBusPendingReply<QVariantMap> reply = *watcher;
            watcher->deleteLater();
            const auto meta = reply.isValid() ? reply.value() : QVariantMap{};
            const auto info = imageInfo(meta, client, dpr);
            const auto id = meta.value(u"windowId"_s);
            if (!info || id.metaType().id() != QMetaType::QString) {
                finish({});
                return;
            }
            auto *worker = new QFutureWatcher<QImage>(this);
            connect(worker, &QFutureWatcherBase::finished, this, [this, worker] {
                auto image = worker->future().takeResult();
                worker->deleteLater();
                finish(std::move(image));
            });
            worker->setFuture(QtConcurrent::run([source = m_source, fd = std::move(m_reader),
                stop = m_stop.get_token(), peer = m_owners[0], id = id.toString(),
                title, info = *info]() mutable -> QImage {
                // Keep ownership local so it closes before the future reports
                // completion, including when the peer supplies a decoy window.
                auto reader = std::move(fd);
                if (!verifyWindow(source, peer, id, title, stop))
                    return {};
                return readImage(reader->get(), info, source, stop);
            }));
        });
    }

    void finish(QImage image)
    {
        m_reader.reset();
        if (image.isNull())
            image = std::move(m_fallback);
        m_fallback = {};
        m_save(std::move(image));
    }

    QWidget &m_window;
    QImage m_fallback;
    Source m_source;
    std::function<void(QImage)> m_save;
    std::stop_source m_stop;
    std::unique_ptr<Fd> m_reader;
    wl_callback *m_frameCallback = nullptr;
    std::array<QString, 2> m_owners;
    int m_ownersPending = 2;
};
}

std::unique_ptr<QObject> capture(QWidget &window, QImage fallback, const Source *testSource,
                                 std::function<void(QImage)> save)
{
    const bool kde = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':').contains(u"KDE"_s);
    const auto platform = QGuiApplication::platformName();
    if (!kde || (!testSource && platform != u"xcb" && !platform.startsWith(u"wayland"))) {
        save(std::move(fallback));
        return {};
    }
    return std::make_unique<Capture>(window, std::move(fallback),
        testSource ? *testSource : Source{.bus = QDBusConnection::sessionBus(), .pid = int(::getpid())},
        std::move(save));
}
}
