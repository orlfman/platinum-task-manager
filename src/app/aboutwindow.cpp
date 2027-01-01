// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aboutwindow.h"
#include "foreignclose_p.h"
#include <sys/stat.h>
#include "processes/appcontrol.h"
#include "cpu/cpupage.h"
#include "data/detached_p.h"
#include "ui/iconfiles.h"
#include "ui/labeltips_p.h"
#include "ui/memorysize_p.h"
#include "disk/diskpage.h"
#include "network/netpage.h"
#include "gpu/gpupage.h"
#include "gpu/gpuhelper.h"
#include "processes/procpage.h"
#include "preferences/preferences.h"
#include "preferences/clocksettings.h"
#include "preferences/privaction.h"
#include "screenshot.h"

#include <KIconLoader>
#include "processes/windowtasks.h"
#include <QPluginLoader>
#include <QSignalBlocker>
#include <QSocketNotifier>
#include <QUuid>

#include <QAbstractTableModel>
#include <QActionGroup>
#include <QCollator>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QThread>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QIcon>
#include <QIconEngine>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QStackedWidget>
#include <QToolButton>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QShortcut>
#include <QStyleOptionToolButton>
#include <QResizeEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QSizeGrip>
#include <QStandardPaths>
#include <QStyleOptionProgressBar>
#include <QStyledItemDelegate>
#include <QFile>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWindow>
#include <QtConcurrentRun>

#include <algorithm>
#include <mutex>
#include <chrono>
#include <cmath>
#include <csignal>
#include <limits>
#include <fcntl.h>
#include <numeric>
#include <utility>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace About
{
namespace
{
// A message with only OK. It doesn't run an event loop of its own.
QMessageBox *openMessage(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text)
{
    auto *message = new QMessageBox(icon, title, QString(), QMessageBox::Ok, parent);
    message->setTextFormat(Qt::PlainText);
    message->setText(text);
    message->setAttribute(Qt::WA_DeleteOnClose);
    message->open();
    return message;
}

constexpr int IconSize = 16;
// Cold Wayland enumeration on the desktop ended within 2.3 ms in ten
// runs. Leave room for slower dispatch and cap a continuously changing list.
constexpr int CloseQuietMs = 100;
constexpr int CloseSettleCapMs = 1000;
constexpr int CloseWindowsMs = 3000;
constexpr int CloseGraceMs = 2000;
constexpr auto ApplicationsPageShortcut = Qt::CTRL | Qt::Key_1;
constexpr auto ProcessesPageShortcut = Qt::CTRL | Qt::Key_2;
constexpr auto CpuPageShortcut = Qt::CTRL | Qt::Key_3;
constexpr auto MemoryPageShortcut = Qt::CTRL | Qt::Key_4;
constexpr auto DiskPageShortcut = Qt::CTRL | Qt::Key_5;
constexpr auto NetworkPageShortcut = Qt::CTRL | Qt::Key_6;
constexpr auto GpuPageShortcut = Qt::CTRL | Qt::Key_7;
enum Column { Application, Cpu, Memory, Share, ColumnCount };
constexpr int ShareRole = Qt::UserRole;

QIcon tuxIcon()
{
    return QIcon(u":/tux/sit3-shine.7.gif"_s);
}

QString textTooltip(const QString &text)
{
    return u"<qt>"_s + text.toHtmlEscaped() + u"</qt>"_s;
}

// Quantize CPU percentage to displayed tenths of a percent so model diffing
// and cell formatting agree exactly and ignore sub-display noise.
std::optional<int> cpuDisplayTenths(const std::optional<double> &percent)
{
    if (!percent) {
        return std::nullopt;
    }
    return std::clamp(int(std::lround(*percent * 10.0)), 0, 1000);
}

QString formatCpuPercent(double percent)
{
    const int tenths = *cpuDisplayTenths(percent);
    return QObject::tr("%1%").arg(QLocale().toString(tenths / 10.0, 'f', 1));
}

QString swapDescription(const SwapDevice &swap)
{
    const auto size = readableSize(swap.kib);
    const auto device = QFileInfo(swap.path).fileName();
    if (device.startsWith(u"zram"_s) && swap.type == u"partition"_s) {
        return QObject::tr("%1 compressed (zram)").arg(size);
    }
    if (swap.type == u"file"_s) {
        return QObject::tr("%1 swap file").arg(size);
    }
    return QObject::tr("%1 on %2").arg(size, device);
}

QLabel *plainLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QFont secondaryFont(const QFont &base)
{
    QFont smaller = base;
    if (smaller.pointSizeF() > 0) {
        smaller.setPointSizeF(std::max(7.0, smaller.pointSizeF() - 1.5));
    } else if (smaller.pixelSize() > 0) {
        smaller.setPixelSize(std::max(9, smaller.pixelSize() - 2));
    }
    return smaller;
}

QString formatCpuIdList(const QList<int> &cpus)
{
    if (cpus.isEmpty()) {
        return {};
    }
    if (cpus.size() == 1) {
        return QObject::tr("CPU %1").arg(cpus.front());
    }
    QStringList parts;
    parts.reserve(cpus.size() - 1);
    for (qsizetype i = 0; i < cpus.size() - 1; ++i) {
        parts.append(QString::number(cpus[i]));
    }
    return QObject::tr("CPUs %1 and %2").arg(parts.join(u", "_s), QString::number(cpus.back()));
}

// The core/thread and favored-core lines under the processor name are hidden
// for now: that information moves to the planned CPU tab (user, 2026-12-02).
// The data, formatting and the processor tooltip stay; flip this to show the
// lines again.
constexpr bool ShowProcessorCounts = false;

QString formatProcessorCounts(const MachineInfo &machine)
{
    const auto threadsText = [](int n) {
        return n == 1 ? QObject::tr("1 thread") : QObject::tr("%1 threads").arg(n);
    };
    const auto coresText = [](int n) {
        return n == 1 ? QObject::tr("1 core") : QObject::tr("%1 cores").arg(n);
    };
    if (machine.cpuCores && machine.cpuThreads) {
        if (machine.performanceCores && machine.efficiencyCores) {
            return QObject::tr("%1 (%2 P + %3 E), %4")
                .arg(coresText(*machine.cpuCores))
                .arg(*machine.performanceCores)
                .arg(*machine.efficiencyCores)
                .arg(threadsText(*machine.cpuThreads));
        }
        return QObject::tr("%1, %2").arg(coresText(*machine.cpuCores), threadsText(*machine.cpuThreads));
    }
    if (machine.cpuThreads) {
        return threadsText(*machine.cpuThreads);
    }
    return {};
}

QString formatFavoredLine(const FavoredCpuInfo &favored)
{
    return favored.count == 1 ? QObject::tr("1 favored core") : QObject::tr("%1 favored cores").arg(favored.count);
}

QString formatLinesTooltip(const QStringList &lines)
{
    QStringList escaped;
    escaped.reserve(lines.size());
    for (const auto &line : lines) {
        escaped.append(line.toHtmlEscaped());
    }
    return u"<qt>"_s + escaped.join(u"<br>"_s) + u"</qt>"_s;
}

QString formatProcessorTooltip(const MachineInfo &machine, const QString &countsLine)
{
    QStringList lines;
    lines.append(!machine.cpuRawModel.isEmpty() ? machine.cpuRawModel : machine.cpuModel);
    if (!countsLine.isEmpty()) {
        lines.append(countsLine);
    }
    if (machine.offlineCpus && *machine.offlineCpus > 0) {
        lines.append(QObject::tr("Offline CPUs: %1").arg(*machine.offlineCpus));
    }
    if (machine.favoredCores) {
        const auto &f = *machine.favoredCores;
        const QString cpuList = formatCpuIdList(f.cpus);
        const QString others = f.fromPerformanceCores ? QObject::tr("other P-cores") : QObject::tr("other cores");
        if (f.source == FavoredCpuInfo::Source::Cppc) {
            lines.append(QObject::tr("Favored: %1 (CPPC highest performance %2, %3 %4)")
                             .arg(cpuList)
                             .arg(f.highestValue)
                             .arg(others)
                             .arg(f.otherMaxValue));
        } else {
            lines.append(QObject::tr("Favored: %1 (max clock %2 GHz, %3 %4 GHz)")
                             .arg(cpuList,
                                  QLocale().toString(f.highestValue / 1e6, 'f', 2),
                                  others,
                                  QLocale().toString(f.otherMaxValue / 1e6, 'f', 2)));
        }
    }
    return formatLinesTooltip(lines);
}

QString formatGpuTooltip(const GpuInfo &gpu)
{
    QStringList lines;
    lines.append(gpu.name);
    if (!gpu.rawName.isEmpty() && gpu.rawName != gpu.name) {
        lines.append(gpu.rawName);
    }
    if (!gpu.vendor.isEmpty()) {
        lines.append(QObject::tr("Vendor: %1").arg(gpu.vendor));
    }
    if (!gpu.pciAddress.isEmpty()) {
        lines.append(QObject::tr("PCI address: %1").arg(gpu.pciAddress));
    } else if (!gpu.drmCard.isEmpty()) {
        lines.append(QObject::tr("Device: %1").arg(gpu.drmCard));
    }
    if (!gpu.driver.isEmpty()) {
        lines.append(QObject::tr("Driver: %1").arg(gpu.driver));
    }
    if (gpu.hasPciIds) {
        const auto ids = u"%1:%2"_s.arg(gpu.vendorId, 4, 16, QChar(u'0')).arg(gpu.deviceId, 4, 16, QChar(u'0'));
        lines.append(gpu.revision ? QObject::tr("PCI ID: %1 (rev %2)").arg(ids).arg(*gpu.revision, 2, 16, QChar(u'0'))
                                  : QObject::tr("PCI ID: %1 (revision unknown)").arg(ids));
    }
    if (gpu.bootVga) {
        lines.append(QObject::tr("Boot display device"));
    }
    return formatLinesTooltip(lines);
}

QLabel *memoryField(QGridLayout *layout, int row, int column, const QString &caption, QList<QLabel *> &captions)
{
    layout->setColumnStretch(column, 1);
    auto *captionLabel = plainLabel(caption);
    captions.append(captionLabel);
    layout->addWidget(captionLabel, row, column);
    auto *value = plainLabel(QObject::tr("Reading…"));
    value->setAccessibleName(caption);
    QFont font = value->font();
    font.setBold(true);
    value->setFont(font);
    layout->addWidget(value, row + 1, column);
    return value;
}

class ShareDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // Let the item view paint its background and focus before drawing the
        // meter through the active Qt Widgets style.
        QStyledItemDelegate::paint(painter, option, index);
        const auto fraction = index.data(ShareRole);
        if (!fraction.isValid() || !option.widget) {
            return;
        }
        QStyleOptionProgressBar bar;
        bar.initFrom(option.widget);
        bar.rect = option.rect.adjusted(8, 2, -8, -2);
        if (bar.rect.isEmpty()) {
            return;
        }
        bar.state |= QStyle::State_Horizontal;
        bar.minimum = 0;
        bar.maximum = 10000;
        bar.textVisible = false;
        const double share = fraction.toDouble();
        const int trackWidth = std::max(1, bar.rect.width() - 4);
        const int onePixel = (bar.maximum + trackWidth - 1) / trackWidth;
        bar.progress = share > 0 ? std::max(onePixel, qRound(share * bar.maximum)) : 0;
        painter->save();
        painter->setClipRect(bar.rect, Qt::IntersectClip);
        option.widget->style()->drawControl(QStyle::CE_ProgressBar, &bar, painter, option.widget);
        painter->restore();
    }
};
}

class ApplicationMemoryModel : public QAbstractTableModel
{
public:
    enum class ShareMetric { Ram, Cpu };

    explicit ApplicationMemoryModel(QObject *parent)
        : QAbstractTableModel(parent)
    {
        qApp->installEventFilter(this);
        connect(KIconLoader::global(), &KIconLoader::iconChanged, this, &ApplicationMemoryModel::scheduleIconReload);
    }

    ShareMetric shareMetric() const { return m_shareMetric; }

    // Sorting (user, 2026-12-02): Application A–Z first (case-insensitive,
    // locale-aware), CPU and Memory highest first; clicking again reverses.
    // Rows without a value yet stay at the bottom in both directions.
    Column sortColumn() const { return m_sortColumn; }
    Qt::SortOrder sortOrder() const { return m_sortOrder; }
    static Qt::SortOrder defaultSortOrder(int column)
    {
        return column == Application ? Qt::AscendingOrder : Qt::DescendingOrder;
    }

    void setSort(int column, Qt::SortOrder order)
    {
        if ((column != Application && column != Cpu && column != Memory)
            || (column == m_sortColumn && order == m_sortOrder)) {
            return;
        }
        m_sortColumn = Column(column);
        m_sortOrder = order;
        resortRows();
    }

    static QString shareHeading(ShareMetric metric)
    {
        return metric == ShareMetric::Cpu ? tr("Share of CPU") : tr("Share of RAM");
    }

    static QString unavailableText() { return tr("Unavailable"); }
    static QString approximateText(quint64 kib) { return tr("≈ %1").arg(readableSize(kib)); }
    static QString cpuPlaceholder() { return tr("—"); }

    void setShareMetric(ShareMetric metric)
    {
        if (m_shareMetric == metric) {
            return;
        }
        m_shareMetric = metric;
        Q_EMIT headerDataChanged(Qt::Horizontal, Share, Share);
        if (!m_rows.isEmpty()) {
            Q_EMIT dataChanged(index(0, Share), index(rowCount() - 1, Share),
                               {ShareRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
        }
    }

    void scheduleIconReload()
    {
        if (m_iconReloadPending) {
            return;
        }
        m_iconReloadPending = true;
        QTimer::singleShot(0, this, [this] {
            m_iconReloadPending = false;
            m_fallbackIcon = QIcon::fromTheme(u"application-x-executable"_s);
            QSet<QString> changed;
            for (auto icon = m_icons.begin(); icon != m_icons.end(); ++icon) {
                if (icon->themed) {
                    *icon = loadIcon(icon.key());
                    changed.insert(icon.key());
                }
            }
            iconsChanged(changed);
        });
    }

    void setIconScale(qreal scale) { m_files.setScale(scale, m_icons); }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : ColumnCount; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal) {
            return {};
        }
        if (role == Qt::TextAlignmentRole && (section == Cpu || section == Memory)) {
            return int(Qt::AlignRight | Qt::AlignVCenter);
        }
        if (role == Qt::ToolTipRole) {
            if (section == Cpu) {
                return tr("Share of total CPU capacity (0–100%) over the previous %1-second interval. "
                          "The system row includes CPU usage that could not be assigned to an application.")
                    .arg(MemoryCollector::SampleInterval.count());
            }
            if (section == Memory) {
                return tr("App memory is proportional set size (PSS). It normally refreshes every %1 seconds "
                          "and refreshes sooner when the app's processes change. A figure with ≈ is estimated, because the app doesn't "
                          "let others read its exact memory. The system estimate uses the latest app readings.")
                    .arg(MemoryCollector::PssInterval.count());
            }
            if (section == Share) {
                return m_shareMetric == ShareMetric::Cpu
                    ? tr("Share of total CPU capacity (0–100%) over the previous %1-second interval. "
                         "Click to show RAM instead.")
                          .arg(MemoryCollector::SampleInterval.count())
                    : tr("Share of total system RAM. Click to show CPU instead.");
            }
        }
        if (role != Qt::DisplayRole) {
            return {};
        }
        switch (section) {
        case Application: return tr("Application");
        case Cpu: return tr("CPU");
        case Memory: return tr("Memory");
        case Share: return shareHeading(m_shareMetric);
        default: return {};
        }
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_rows.size()) {
            return {};
        }
        const auto &entry = m_rows[index.row()];
        const auto &app = entry.app;
        if (m_cpuMeasuring && (index.column() == Cpu || (index.column() == Share && m_shareMetric == ShareMetric::Cpu))) {
            if (role == Qt::DisplayRole)
                return cpuPlaceholder();
            if (role == Qt::TextAlignmentRole && index.column() == Share)
                return int(Qt::AlignCenter);
            if (role == Qt::ToolTipRole || role == Qt::AccessibleTextRole)
                return tr("Measuring CPU usage");
        }
        switch (role) {
        case Qt::DisplayRole:
            if (index.column() == Application) {
                return app.name;
            }
            if (index.column() == Cpu) {
                return entry.cpuText;
            }
            if (index.column() == Memory) {
                return entry.memoryText;
            }
            break;
        case Qt::DecorationRole:
            if (index.column() == Application) {
                return m_icons.value(app.icon).icon;
            }
            break;
        case Qt::TextAlignmentRole:
            if (index.column() == Cpu || index.column() == Memory) {
                return int(Qt::AlignRight | Qt::AlignVCenter);
            }
            break;
        case Qt::ToolTipRole:
            if (app.id.isEmpty()
                && (index.column() == Cpu || (index.column() == Share && m_shareMetric == ShareMetric::Cpu))) {
                const auto estimate = tr("Estimated system CPU usage after subtracting measured application usage. "
                                         "Small amounts can show as 0% because the counters are sampled separately.");
                return index.column() == Share && entry.cpuTenths
                    ? tr("%1 of CPU. %2").arg(entry.cpuText, estimate) : estimate;
            }
            if (index.column() == Application) {
                return textTooltip(app.name);
            }
            if (app.id.isEmpty() && index.column() == Memory) {
                return app.partial
                    ? tr("Estimated system memory. Some application processes could not be measured.")
                    : app.approximate()
                    ? tr("Estimated system memory. The memory of some applications is approximate, so this can be a little too low.")
                    : tr("Estimated system memory after subtracting application memory excluding file-backed pages.");
            }
            if (index.column() == Cpu) {
                return entry.cpuTenths
                    ? textTooltip(tr("%1: %2 of total CPU over the last %3 seconds.")
                                      .arg(app.name, entry.cpuText, QString::number(MemoryCollector::SampleInterval.count())))
                    : textTooltip(tr("%1: CPU usage is measured across two samples.").arg(app.name));
            }
            using Estimate = AppMemory::Estimate;
            if (index.column() == Memory && app.estimate != Estimate::None) {
                auto text = app.estimate == Estimate::Small
                    ? tr("%1: a small part of the memory is estimated, because some processes don't let others read it exactly.")
                    : app.estimate == Estimate::Part
                    ? tr("%1: approximate. Some of its processes don't let others read their exact memory. What they share is "
                         "counted once, so the true figure can be larger or smaller.")
                    : app.pids.size() == 1
                    ? tr("%1: approximate. This application doesn't let others read its exact memory. The true figure is probably smaller.")
                    : tr("%1: approximate. This application doesn't let others read its exact memory. What its processes share is "
                         "counted once, so the true figure can be larger or smaller.");
                if (app.partial)
                    text += u' ' + tr("Some processes could not be measured.");
                return textTooltip(text.arg(app.name));
            }
            if (index.column() == Memory && app.partial) {
                return textTooltip(tr("%1: some processes could not be measured.").arg(app.name));
            }
            [[fallthrough]];
        case Qt::AccessibleTextRole:
            if (index.column() == Memory && role == Qt::AccessibleTextRole && marked(app)) {
                return tr("approximately %1").arg(readableSize(*app.kib));
            }
            if (index.column() == Cpu) {
                return entry.cpuTenths ? tr("%1 CPU").arg(entry.cpuText) : unavailableText();
            }
            if (index.column() == Share) {
                if (m_shareMetric == ShareMetric::Cpu) {
                    return entry.cpuTenths ? tr("%1 of CPU").arg(entry.cpuText) : unavailableText();
                }
                const auto share = shareValue(entry);
                const auto percent = share ? QLocale().toString(100 * *share, 'f', 1) : QString();
                return !share ? unavailableText() : marked(app) ? tr("approximately %1% of RAM").arg(percent) : tr("%1% of RAM").arg(percent);
            }
            break;
        case ShareRole:
            if (const auto share = shareValue(entry)) {
                return *share;
            }
            break;
        }
        return {};
    }

    const AppMemory &appAt(int row) const { return m_rows.at(row).app; }

    const AppMemory *appById(const QString &id) const
    {
        const auto row = std::ranges::find(m_rows, id, [](const auto &entry) { return entry.app.id; });
        return row == m_rows.cend() ? nullptr : &row->app;
    }

    void setCpuMeasuring(bool measuring)
    {
        if (m_cpuMeasuring == measuring)
            return;
        m_cpuMeasuring = measuring;
        if (m_rows.isEmpty())
            return;
        Q_EMIT dataChanged(index(0, Cpu), index(rowCount() - 1, Cpu));
        if (m_shareMetric == ShareMetric::Cpu)
            Q_EMIT dataChanged(index(0, Share), index(rowCount() - 1, Share));
    }

    void update(QList<AppMemory> rows, std::optional<quint64> total, bool preserveCpu)
    {
        if (preserveCpu) {
            // Keep the last regular interval visible while refreshing the
            // application list after End Task.
            for (auto &row : rows) {
                const auto previous = std::ranges::find_if(std::as_const(m_rows),
                    [&](const auto &entry) { return entry.app.id == row.id; });
                row.cpuPercent = previous == m_rows.cend() ? std::nullopt : previous->app.cpuPercent;
            }
        }
        QSet<QString> ids;
        QHash<QString, CachedIcon> icons;
        for (auto &row : rows) {
            ids.insert(row.id);
            // Give the system icon a resource key separate from the generic icon.
            if (row.id.isEmpty()) {
                row.icon = u":/tux/sit3-shine.7.gif"_s;
            }
            if (!icons.contains(row.icon)) {
                icons.insert(row.icon, m_icons.contains(row.icon) ? m_icons.value(row.icon) : loadIcon(row.icon));
            }
        }
        for (auto icon = m_icons.cbegin(); icon != m_icons.cend(); ++icon) {
            if (IconFiles::isFile(icon.key()) && !icons.contains(icon.key()))
                m_files.forget(icon.key());
        }
        m_icons = std::move(icons);
        // Order the sample by the current sort; the pass below then moves
        // existing rows into place, which keeps selection and scrolling.
        std::ranges::stable_sort(rows, [this](const AppMemory &left, const AppMemory &right) {
            return lessThan(left, cpuDisplayTenths(left.cpuPercent), right, cpuDisplayTenths(right.cpuPercent));
        });
        const bool totalChanged = m_total != total;
        m_total = total;
        for (int row = rowCount() - 1; row >= 0; --row) {
            if (!ids.contains(m_rows[row].app.id)) {
                beginRemoveRows({}, row, row);
                m_rows.removeAt(row);
                endRemoveRows();
            }
        }
        for (int row = 0; row < rows.size(); ++row) {
            auto &incoming = rows[row];
            const auto it = std::find_if(m_rows.cbegin() + row, m_rows.cend(),
                                         [&](const auto &existing) { return existing.app.id == incoming.id; });
            const int oldRow = int(it - m_rows.cbegin());
            const auto incomingCpuTenths = cpuDisplayTenths(incoming.cpuPercent);
            if (it == m_rows.cend()) {
                const QString cpuText = formatCpuTenths(incomingCpuTenths);
                const QString memoryText = formatMemory(incoming);
                beginInsertRows({}, row, row);
                m_rows.insert(row, {std::move(incoming), incomingCpuTenths, cpuText, memoryText});
                endInsertRows();
                continue;
            }
            if (oldRow != row) {
                beginMoveRows({}, oldRow, oldRow, {}, row);
                m_rows.move(oldRow, row);
                endMoveRows();
            }
            auto &entry = m_rows[row];
            auto &previous = entry.app;
            const bool nameChanged = previous.name != incoming.name;
            const bool iconChanged = previous.icon != incoming.icon;
            const bool cpuChanged = entry.cpuTenths != incomingCpuTenths;
            const bool memoryChanged = previous.kib != incoming.kib;
            // What the tooltips say about the figure.
            const bool partialChanged = previous.partial != incoming.partial || previous.estimate != incoming.estimate
                || (incoming.estimate == AppMemory::Estimate::All && (previous.pids.size() == 1) != (incoming.pids.size() == 1));
            previous = std::move(incoming);
            if (cpuChanged) {
                entry.cpuTenths = incomingCpuTenths;
                entry.cpuText = formatCpuTenths(incomingCpuTenths);
            }
            if (memoryChanged || partialChanged) {
                entry.memoryText = formatMemory(entry.app);
            }
            if (nameChanged || iconChanged) {
                Q_EMIT dataChanged(index(row, Application), index(row, Application));
            }
            if (cpuChanged) {
                Q_EMIT dataChanged(index(row, Cpu), index(row, Cpu));
            }
            if (memoryChanged || partialChanged) {
                Q_EMIT dataChanged(index(row, Memory), index(row, Memory));
            }
            if (m_shareMetric == ShareMetric::Cpu) {
                if (cpuChanged) {
                    Q_EMIT dataChanged(index(row, Share), index(row, Share));
                }
            } else if (memoryChanged || partialChanged || totalChanged) {
                Q_EMIT dataChanged(index(row, Share), index(row, Share));
            }
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp) {
            if (event->type() == QEvent::ThemeChange) {
                scheduleIconReload();
            } else if (event->type() == QEvent::LocaleChange) {
                m_collator = makeCollator();
                for (auto &entry : m_rows) {
                    entry.cpuText = formatCpuTenths(entry.cpuTenths);
                    entry.memoryText = formatMemory(entry.app);
                }
                if (!m_rows.isEmpty()) {
                    Q_EMIT dataChanged(index(0, Cpu), index(rowCount() - 1, Memory), {Qt::DisplayRole});
                    Q_EMIT dataChanged(index(0, Cpu), index(rowCount() - 1, Cpu),
                                       {Qt::ToolTipRole, Qt::AccessibleTextRole});
                    Q_EMIT dataChanged(index(0, Memory), index(rowCount() - 1, Memory), {Qt::AccessibleTextRole});
                    Q_EMIT dataChanged(index(0, Share), index(rowCount() - 1, Share),
                                       {Qt::ToolTipRole, Qt::AccessibleTextRole});
                }
                resortRows();
            }
        }
        return QAbstractTableModel::eventFilter(watched, event);
    }

private:
    struct CachedIcon {
        QIcon icon;
        bool themed = false;
    };

    struct Row {
        AppMemory app;
        std::optional<int> cpuTenths;
        QString cpuText;
        QString memoryText;
    };

    static QCollator makeCollator()
    {
        QCollator collator; // the default locale, so it follows LocaleChange
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        return collator;
    }

    // CPU sorts by the displayed tenth of a percent, so rows only move when
    // the number on screen changes. Ties fall back to name order.
    bool lessThan(const AppMemory &left, const std::optional<int> &leftCpu,
                  const AppMemory &right, const std::optional<int> &rightCpu) const
    {
        const auto byName = [&](bool ascending) {
            const int order = m_collator.compare(left.name, right.name);
            if (order != 0) {
                return ascending ? order < 0 : order > 0;
            }
            return ascending ? left.id < right.id : left.id > right.id;
        };
        if (m_sortColumn == Application) {
            return byName(m_sortOrder == Qt::AscendingOrder);
        }
        std::optional<quint64> leftValue = left.kib;
        std::optional<quint64> rightValue = right.kib;
        if (m_sortColumn == Cpu) {
            leftValue = leftCpu ? std::optional<quint64>(quint64(*leftCpu)) : std::nullopt;
            rightValue = rightCpu ? std::optional<quint64>(quint64(*rightCpu)) : std::nullopt;
        }
        if (leftValue.has_value() != rightValue.has_value()) {
            return leftValue.has_value(); // values first, "—"/"Unavailable" last
        }
        if (leftValue && *leftValue != *rightValue) {
            return m_sortOrder == Qt::DescendingOrder ? *leftValue > *rightValue : *leftValue < *rightValue;
        }
        return byName(true);
    }

    // Reorders existing rows after a sort or locale change, keeping
    // persistent indexes (selection, current row) on their application.
    void resortRows()
    {
        if (m_rows.size() < 2) {
            return;
        }
        Q_EMIT layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);
        const auto before = persistentIndexList();
        QStringList ids;
        ids.reserve(before.size());
        for (const auto &index : before) {
            ids.append(m_rows[index.row()].app.id);
        }
        std::ranges::stable_sort(m_rows, [this](const Row &left, const Row &right) {
            return lessThan(left.app, left.cpuTenths, right.app, right.cpuTenths);
        });
        QHash<QString, int> rowOf;
        for (int row = 0; row < m_rows.size(); ++row) {
            rowOf.insert(m_rows[row].app.id, row);
        }
        QModelIndexList after;
        after.reserve(before.size());
        for (qsizetype i = 0; i < before.size(); ++i) {
            after.append(index(rowOf.value(ids[i]), before[i].column()));
        }
        changePersistentIndexList(before, after);
        Q_EMIT layoutChanged({}, QAbstractItemModel::VerticalSortHint);
    }

    static QString formatCpuTenths(const std::optional<int> &tenths)
    {
        return tenths ? QObject::tr("%1%").arg(QLocale().toString(*tenths / 10.0, 'f', 1)) : cpuPlaceholder();
    }

    // The system's row is always an estimate and says so in its tooltip.
    static bool marked(const AppMemory &app) { return app.approximate() && app.kib && !app.id.isEmpty(); }

    static QString formatMemory(const AppMemory &app)
    {
        return marked(app) ? approximateText(*app.kib) : app.kib ? readableSize(*app.kib) : unavailableText();
    }

    // A file shows the general icon until it's there, see showFile().
    CachedIcon loadIcon(const QString &name)
    {
        if (name.startsWith(u":/"_s)) {
            const QIcon image(name);
            if (!image.isNull()) {
                return {image, false};
            }
        }
        if (IconFiles::isFile(name)) {
            m_files.load(name);
        }
        if (name.isEmpty() || IconFiles::isFile(name)) {
            return {m_fallbackIcon, true};
        }
        return {QIcon::fromTheme(name, m_fallbackIcon), true};
    }

    void showFile(const QString &path, const QIcon &icon)
    {
        if (const auto cached = m_icons.find(path); cached != m_icons.end()) {
            *cached = {icon, false};
            iconsChanged({path});
        }
    }

    void iconsChanged(const QSet<QString> &names)
    {
        for (int row = 0; row < rowCount(); ++row) {
            if (names.contains(m_rows[row].app.icon)) {
                const auto cell = index(row, Application);
                Q_EMIT dataChanged(cell, cell, {Qt::DecorationRole});
            }
        }
    }

    std::optional<double> shareValue(const Row &entry) const
    {
        if (m_shareMetric == ShareMetric::Cpu) {
            if (m_cpuMeasuring || !entry.cpuTenths) {
                return std::nullopt;
            }
            return std::clamp(*entry.cpuTenths / 1000.0, 0.0, 1.0);
        }
        if (!entry.app.kib || m_total.value_or(0) == 0) {
            return std::nullopt;
        }
        return std::min(1.0, double(*entry.app.kib) / *m_total);
    }

    QIcon m_fallbackIcon = QIcon::fromTheme(u"application-x-executable"_s);
    QHash<QString, CachedIcon> m_icons;
    IconFiles m_files{IconSize, [this](const QString &path, const QIcon &icon) { showFile(path, icon); }};
    bool m_iconReloadPending = false;
    ShareMetric m_shareMetric = ShareMetric::Ram;
    bool m_cpuMeasuring = false;
    Column m_sortColumn = Application;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    QCollator m_collator = makeCollator();
    QList<Row> m_rows;
    std::optional<quint64> m_total;
};

class SettingsMenu final : public QMenu
{
public:
    explicit SettingsMenu(AboutWindow *window) : QMenu(window), m_window(window), m_root(this)
    {
        m_intervalMenu = new SettingsMenu(this);
        m_intervalMenu->setTitle(AboutWindow::tr("Update Interval"));
        addMenu(m_intervalMenu);
        m_intervalSeparator = addSeparator();

        auto *group = new QActionGroup(m_intervalMenu);
        using Interval = AboutWindow::PageInterval;
        const auto addInterval = [this, group](Interval interval, const QString &text) {
            auto *action = m_intervalMenu->addAction(text, m_window, [this, interval] {
                if (m_intervalPage && *m_intervalPage == m_window->m_page)
                    m_window->setPageInterval(*m_intervalPage, interval);
            });
            action->setCheckable(true);
            action->setData(int(interval));
            group->addAction(action);
        };
        addInterval(Interval::Inherit, {});
        for (const auto rate : UpdateRates)
            addInterval(rate, intervalText(rate));
        m_intervalMenu->addSeparator();
        addInterval(Interval::Paused, AboutWindow::tr("Paused"));
    }

    void syncDefault()
    {
        m_intervalMenu->actions().first()->setText(
            AboutWindow::tr("Default (%1)").arg(intervalText(m_window->m_defaultInterval)));
    }

    void popupAbove(const QWidget *anchor)
    {
        const auto page = m_window->m_page;
        using Page = AboutWindow::Page;
        const bool hasInterval = page == Page::Cpu || page == Page::Memory || page == Page::Disk
            || page == Page::Network || page == Page::Gpu;
        m_window->m_toggleShareMetric->setVisible(page == Page::Applications);
        m_intervalMenu->menuAction()->setVisible(hasInterval);
        m_intervalSeparator->setVisible(hasInterval);
        if (hasInterval) {
            syncDefault();
            const auto current = m_window->intervalChoice(page);
            for (auto *action : m_intervalMenu->actions()) {
                if (action->isCheckable() && action->data().toInt() == int(current)) {
                    action->setChecked(true);
                    break;
                }
            }
            m_intervalPage = page;
        } else {
            m_intervalPage.reset();
        }
        syncIntel();
        popup(anchor->mapToGlobal(QPoint(0, -sizeHint().height())));
    }

    void syncIntel()
    {
        const auto *gpu = m_window->m_page == AboutWindow::Page::Gpu ? m_window->m_gpuPage : nullptr;
        const auto *card = gpu ? gpu->intelCard() : nullptr;
        m_card = card ? gpu->selected() : -1;
        if (card) {
            if (!m_usageMenu) {
                m_usageMenu = new SettingsMenu(this);
                m_usageMenu->setTitle(AboutWindow::tr("Intel Usage"));
                insertMenu(m_intervalSeparator, m_usageMenu);
                auto *group = new QActionGroup(m_usageMenu);
                for (auto source : {IntelSource::Whole, IntelSource::Apps}) {
                    auto *item = m_usageMenu->addAction(AboutWindow::tr("Apps only"), m_window, [this, source] {
                        if (m_card >= 0 && m_window->m_page == AboutWindow::Page::Gpu
                            && m_window->m_gpuPage->selected() == m_card)
                            m_window->chooseIntel(m_card, source);
                    });
                    item->setCheckable(true);
                    group->addAction(item);
                }
            }
            const auto choice = gpu->choice();
            const auto items = m_usageMenu->actions();
            items.first()->setEnabled(!choice.missing);
            items.first()->setText(choice.missing ? AboutWindow::tr("Whole card (KDE helper not installed)")
                : card->driver == u"xe" ? AboutWindow::tr("Whole card (KDE helper, keeps this GPU awake)")
                                        : AboutWindow::tr("Whole card (KDE helper)"));
            items[choice.source == IntelSource::Apps]->setChecked(true);
        }
        if (m_usageMenu)
            m_usageMenu->menuAction()->setVisible(card != nullptr);
    }

    bool containsFocus(QWidget *focus) const
    {
        const auto *widget = focus ? focus : QApplication::activePopupWidget();
        return widget == this || widget == m_intervalMenu || (m_usageMenu && widget == m_usageMenu);
    }

    void dismissForPageChange()
    {
        // QMenu hides before emitting triggered(). Invalidate the selection
        // even if a page switch occurs during that dismissal.
        m_intervalPage.reset();
        m_card = -1;
        if (isVisible())
            hide();
    }

protected:
    bool event(QEvent *event) override
    {
        // QMenu closes its platform window synchronously for Escape and
        // activation, and closes a submenu the same way during hover or
        // its sloppy-menu timer. Let Qt handle those closes without
        // dismissing the root or rail ourselves.
        switch (event->type()) {
        case QEvent::KeyPress:
        case QEvent::MouseButtonRelease:
        case QEvent::Enter:
        case QEvent::MouseMove:
        case QEvent::Timer: {
            const QScopedValueRollback handling(m_root->m_handlingMenuEvent, true);
            return QMenu::event(event);
        }
        default:
            return QMenu::event(event);
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        // A grabbed popup receives keys in place of the window's shortcuts.
        const auto key = event->keyCombination();
        using Page = AboutWindow::Page;
        if (key == ApplicationsPageShortcut)
            m_window->selectPage(Page::Applications);
        else if (key == ProcessesPageShortcut)
            m_window->selectPage(Page::Processes);
        else if (key == CpuPageShortcut)
            m_window->selectPage(Page::Cpu);
        else if (key == MemoryPageShortcut)
            m_window->selectPage(Page::Memory);
        else if (key == DiskPageShortcut)
            m_window->selectPage(Page::Disk);
        else if (key == GpuPageShortcut)
            m_window->selectPage(Page::Gpu);
        else if (key == NetworkPageShortcut)
            m_window->selectPage(Page::Network);
        else
            QMenu::keyPressEvent(event);
    }

    void showEvent(QShowEvent *event) override
    {
        QMenu::showEvent(event);
        if (auto *handle = windowHandle())
            handle->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // A compositor can close the platform popup without forwarding the click.
        // A close for an already hidden submenu can arrive after Escape.
        if (event->type() == QEvent::Close && isVisible() && !m_root->m_handlingMenuEvent && watched == windowHandle()) {
            m_window->closeOverlay();
            if (this != m_root && m_root->isVisible())
                m_root->hide();
        }
        return QMenu::eventFilter(watched, event);
    }

private:
    explicit SettingsMenu(SettingsMenu *root) : QMenu(root), m_window(root->m_window), m_root(root) {}

    AboutWindow *const m_window;
    SettingsMenu *const m_root;
    int m_card = -1;
    SettingsMenu *m_usageMenu = nullptr;
    SettingsMenu *m_intervalMenu = nullptr;
    QAction *m_intervalSeparator = nullptr;
    std::optional<AboutWindow::Page> m_intervalPage;
    bool m_handlingMenuEvent = false;
};

class ApplicationsMenu final : public QMenu
{
public:
    explicit ApplicationsMenu(AboutWindow *window) : QMenu(window), m_window(window) {}

    void releaseTarget()
    {
        if (m_dispatchDepth)
            m_releaseOnReturn = true;
        else
            m_window->m_applicationMenuRow.reset();
    }

protected:
    bool event(QEvent *event) override
    {
        const QPointer<ApplicationsMenu> alive(this);
        ++m_dispatchDepth;
        const bool handled = QMenu::event(event);
        if (alive && --m_dispatchDepth == 0 && std::exchange(m_releaseOnReturn, false))
            releaseTarget();
        return handled;
    }

private:
    AboutWindow *const m_window;
    int m_dispatchDepth = 0;
    bool m_releaseOnReturn = false;
};

class ApplicationsView final : public QTreeView
{
public:
    explicit ApplicationsView(AboutWindow *window) : m_window(window) {}

protected:
    void contextMenuEvent(QContextMenuEvent *event) override
    {
        event->accept();
        if (event->reason() == QContextMenuEvent::Keyboard) {
            openSelectedMenu();
        } else if (event->reason() == QContextMenuEvent::Mouse) {
            const QPoint pos = viewport()->mapFromGlobal(event->globalPos());
            const QPersistentModelIndex row(indexAt(pos).siblingAtColumn(Application));
            if (viewport()->rect().contains(pos) && row.isValid()) {
                selectionModel()->setCurrentIndex(row, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                const QPoint anchor = event->globalPos();
                if (QApplication::mouseButtons() & Qt::RightButton) {
                    // A context event can arrive before the opening press has
                    // finished dispatching. Keep that press out of the popup.
                    QMetaObject::invokeMethod(this, [this, row, anchor] {
                        m_window->openApplicationMenu(row, anchor);
                    }, Qt::QueuedConnection);
                } else {
                    m_window->openApplicationMenu(row, anchor);
                }
            }
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        const bool unmodified = event->modifiers() == Qt::NoModifier;
        if ((event->key() == Qt::Key_Menu && unmodified)
            || (event->key() == Qt::Key_F10 && event->modifiers() == Qt::ShiftModifier)) {
            if (!event->isAutoRepeat())
                openSelectedMenu();
        } else if (event->key() == Qt::Key_Delete && unmodified && hasFocus()) {
            if (!event->isAutoRepeat() && !QApplication::activePopupWidget()
                && !QApplication::activeModalWidget() && m_window->m_endTask->isEnabled()) {
                m_window->m_endTask->trigger();
            }
        } else {
            QTreeView::keyPressEvent(event);
            return;
        }
        event->accept();
    }

private:
    void openSelectedMenu()
    {
        const auto rows = selectionModel()->selectedRows();
        if (!hasFocus() || rows.isEmpty() || m_window->m_applicationMenuRow)
            return;
        const auto row = rows.front();
        scrollTo(row);
        const QRect visibleRow = visualRect(row).intersected(viewport()->rect());
        if (!visibleRow.isEmpty())
            m_window->openApplicationMenu(row, viewport()->mapToGlobal(visibleRow.bottomLeft()));
    }

    AboutWindow *const m_window;
};

// The rail's panel: the window colour, plus a one-pixel edge (text colour at 20%) on its right
// while it floats over the page as the overlay (#52).
class RailPanel final : public QWidget
{
public:
    bool edge = false;

    void setEdge(bool value)
    {
        edge = value;
        layout()->setContentsMargins(0, 0, edge ? 1 : 0, 0); // keep the rows off the edge
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (edge) {
            // Text at 20% over the window colour: visible in light and dark
            // schemes alike (Breeze Dark's Mid is almost its window colour).
            QColor line = palette().color(QPalette::WindowText);
            line.setAlphaF(0.2f);
            QPainter painter(this);
            painter.fillRect(width() - 1, 0, 1, height(), line);
        }
    }
};

class RailSettingsButton final : public QToolButton
{
public:
    QSize presentationSize(bool expanded) const
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.toolButtonStyle = expanded ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly;
        QSize contents = option.iconSize;
        if (expanded) {
            const auto label = option.fontMetrics.size(Qt::TextShowMnemonic, option.text);
            contents.rwidth() += label.width() + option.fontMetrics.horizontalAdvance(u' ') * 2 + 4;
            contents.setHeight(std::max(contents.height(), label.height()));
        }
        return style()->sizeFromContents(QStyle::CT_ToolButton, &option, contents, this);
    }

    QSize sizeHint() const override
    {
        return presentationSize(toolButtonStyle() == Qt::ToolButtonTextBesideIcon);
    }
};

// Keep the text colour of symbolic icons while the style paints the selected row.
class RailIconEngine final : public QIconEngine
{
public:
    explicit RailIconEngine(QIcon icon) : m_icon(std::move(icon)) {}

    QIconEngine *clone() const override { return new RailIconEngine(m_icon); }
    QString iconName() override { return m_icon.name(); }
    bool isNull() override { return m_icon.isNull(); }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        m_icon.paint(painter, rect, Qt::AlignCenter, iconMode(mode), state);
    }
    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return m_icon.actualSize(size, iconMode(mode), state);
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return m_icon.pixmap(size, iconMode(mode), state);
    }
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        return m_icon.pixmap(size, scale, iconMode(mode), state);
    }

private:
    static QIcon::Mode iconMode(QIcon::Mode mode) { return mode == QIcon::Selected ? QIcon::Normal : mode; }

    QIcon m_icon;
};

// The dock advertises the folded minimum in both modes. Its panel can be
// temporarily parented to the window's overlay without moving the page.
class NavigationRail final : public QWidget
{
public:
    // Space between the rail and the page, part of the rail's widths so the
    // page keeps its width (#51). Same as the page's own spacing.
    static constexpr int Gap = 8;

    NavigationRail()
    {
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        panel = new RailPanel;
        panel->setParent(this);
        panel->setAutoFillBackground(true);
        auto *column = new QVBoxLayout(panel);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(0);
        toggle = new QToolButton;
        toggle->setObjectName(u"navigationToggle"_s);
        column->addWidget(toggle, 0, Qt::AlignLeft);
        list = new QListWidget;
        list->setFrameShape(QFrame::NoFrame);
        // Draw on the panel's window colour, not the item view's Base (#51).
        list->viewport()->setAutoFillBackground(false);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setIconSize(QSize(IconSize, IconSize));
        list->setAccessibleName(tr("Pages"));
        column->addWidget(list);
        for (const auto &name : {tr("Applications"), tr("Processes"), tr("CPU"), tr("Memory"), tr("Disk"), tr("Network"), tr("GPU")}) {
            auto *item = new QListWidgetItem(name, list);
            item->setData(Qt::AccessibleTextRole, name);
        }
        list->setCurrentRow(0);
        settings = new RailSettingsButton;
        settings->setObjectName(u"navigationSettings"_s);
        settings->setText(tr("Settings"));
        settings->setAccessibleName(settings->text());
        settings->setAutoRaise(true);
        settings->setFocusPolicy(Qt::StrongFocus);
        settings->setIconSize(list->iconSize());
        // The expanding list takes the space above the Settings row.
        column->addWidget(settings, 0, Qt::AlignLeft);
        showNames(true);
        reloadIcons();
    }

    void reloadIcons()
    {
        const auto themed = [](std::initializer_list<QString> names) {
            for (const auto &name : names) {
                if (auto icon = QIcon::fromTheme(name); !icon.isNull())
                    return icon;
            }
            return QIcon();
        };
        const auto railIcon = [&](std::initializer_list<QString> names, QStyle::StandardPixmap fallback) {
            auto icon = themed(names);
            if (icon.isNull())
                icon = style()->standardIcon(fallback, nullptr, list);
            return QIcon(new RailIconEngine(std::move(icon)));
        };
        toggle->setIcon(themed({u"application-menu"_s, u"sidebar-collapse"_s}));
        list->item(0)->setIcon(railIcon({u"view-list-icons"_s, u"applications-other"_s}, QStyle::SP_DesktopIcon));
        list->item(1)->setIcon(railIcon({u"view-list-details"_s, u"system-run"_s}, QStyle::SP_FileDialogDetailedView));
        list->item(2)->setIcon(railIcon({u"show-gpu-effects"_s, u"cpu-symbolic"_s, u"cpu"_s, u"computer"_s},
                                   QStyle::SP_ComputerIcon));
        list->item(3)->setIcon(railIcon({u"dialog-memory"_s, u"memory"_s, u"computer"_s}, QStyle::SP_ComputerIcon));
        list->item(4)->setIcon(railIcon({u"drive-harddisk"_s}, QStyle::SP_DriveHDIcon));
        list->item(5)->setIcon(railIcon({u"network-wired"_s, u"network-workgroup"_s}, QStyle::SP_DriveNetIcon));
        list->item(6)->setIcon(railIcon({u"monitor"_s, u"video-display"_s}, QStyle::SP_ComputerIcon));
        settings->setIcon(themed({u"configure"_s, u"settings-configure"_s}));
    }

    void updateWidths()
    {
        // Measure both item presentations with the active style, including its padding.
        QStyleOptionViewItem option;
        option.initFrom(list);
        option.font = list->font(); // initFrom() sets only the metrics (#56)
        option.widget = list;
        option.decorationSize = list->iconSize();
        option.features = QStyleOptionViewItem::HasDecoration;
        const auto rowWidth = [&] {
            return list->style()->sizeFromContents(QStyle::CT_ItemViewItem, &option, {}, list).width();
        };
        const auto foldedSettings = settings->presentationSize(false);
        const auto expandedSettings = settings->presentationSize(true);
        foldedWidth = std::max({toggle->sizeHint().width(), rowWidth(), foldedSettings.width()}) + Gap;
        option.features |= QStyleOptionViewItem::HasDisplay;
        expandedWidth = std::max(foldedWidth, expandedSettings.width() + Gap);
        for (int i = 0; i < list->count(); ++i) {
            option.text = list->item(i)->data(Qt::AccessibleTextRole).toString();
            expandedWidth = std::max(expandedWidth, rowWidth() + Gap);
        }
        minHeight = toggle->sizeHint().height() + std::max(foldedSettings.height(), expandedSettings.height());
        for (int i = 0; i < list->count(); ++i)
            minHeight += list->sizeHintForRow(i);
        if (panel->parentWidget() != this) {
            fitPanel();
        }
        updateGeometry();
    }

    void showNames(bool visible)
    {
        for (int i = 0; i < list->count(); ++i) {
            auto *item = list->item(i);
            const auto name = item->data(Qt::AccessibleTextRole).toString();
            item->setText(visible ? name : QString());
            item->setToolTip(visible ? QString() : name);
        }
        toggle->setToolTip(visible ? tr("Fold navigation") : tr("Expand navigation"));
        toggle->setAccessibleName(toggle->toolTip());
        settings->setToolButtonStyle(visible ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        settings->setToolTip(visible ? QString() : settings->text());
    }

    void setFolded(bool value)
    {
        folded = value;
        showNames(!folded);
        updateGeometry();
    }
    QSize sizeHint() const override { return {folded ? foldedWidth : expandedWidth, minimumSizeHint().height()}; }
    QSize minimumSizeHint() const override { return {foldedWidth, minHeight}; }
    void fitPanel()
    {
        if (panel->parentWidget() == this) {
            panel->setGeometry(0, 0, width() - Gap, height());
        } else {
            // Floating: the panel plus its edge, still clear of the page's text by the gap.
            panel->setGeometry(QRect(pos(), QSize(expandedWidth - Gap + 1, height())));
        }
    }
    void resizeEvent(QResizeEvent *) override { fitPanel(); }
    void moveEvent(QMoveEvent *) override { fitPanel(); }

    RailPanel *panel;
    QToolButton *toggle;
    QListWidget *list;
    RailSettingsButton *settings;
    bool folded = false;
    int minHeight = 0;
    int foldedWidth = 0;
    int expandedWidth = 0;
};

struct AboutWindow::DiskCapture {
    explicit DiskCapture(const SystemPaths &paths) : collector(paths) {}
    DiskCollector collector;
    std::vector<DiskReading> readings;
    bool outdated = false;
};

struct AboutWindow::DiskLists {
    std::mutex mutex;
    QList<DiskInventory> waiting;
    std::optional<DiskFindings> found;
};

struct AboutWindow::NetworkCapture {
    std::unique_ptr<NetworkCollector> collector;
    NetworkInventory inventory;
    std::vector<std::optional<NetworkCounters>> counters;
    std::optional<WifiDetails> wifi;
    int wifiIfindex = 0;
    quint64 inventoryVersion = 0;
    bool inventoryFailed = false;
};

AboutWindow::AboutWindow(SystemPaths paths)
    : m_paths(std::move(paths))
    , m_appReader(std::make_shared<AppReader>(m_paths))
    , m_memoryReaders(std::make_unique<MemoryReaders>(m_paths))
{
    m_clockPolicy.capable = effectivePerfCapability();
    m_clockSettings = std::make_unique<ClockSettings>(m_paths.root);
    m_clockSettings->loaded = [this](UserSettings settings) {
        applySettings(settings);
    };
    m_clockSettings->saved = [this](bool ok) {
        m_saving = false;
        m_saveFailed = !ok;
        updateClockPreferences();
    };
    setWindowTitle(tr("Platinum Task Manager"));
    setWindowIcon(tuxIcon());
    // Label tooltips show only over the text, not over a stretched label's
    // empty width (labeltips_p.h). Removed with the window.
    qApp->installEventFilter(new LabelTextTips(this));

    m_cpuColumns = std::max(1, QThread::idealThreadCount());
    auto *body = new QHBoxLayout(this);
    body->setContentsMargins(16, 12, 16, 6);
    body->setSpacing(0);
    m_rail = new NavigationRail;
    // Starts collapsed, as if folded by hand: widening the window doesn't
    // open it; ≡ does (docked above the threshold, as the overlay below it).
    m_rail->setFolded(true);
    m_manualFold = true;
    body->addWidget(m_rail);
    m_pageLayout = new QVBoxLayout;
    m_pageLayout->setSpacing(8);
    body->addLayout(m_pageLayout, 1);
    m_pages = new QStackedWidget;
    m_applicationsPage = new QWidget;
    auto *appLayout = new QVBoxLayout(m_applicationsPage);
    appLayout->setContentsMargins(0, 0, 0, 0);
    appLayout->setSpacing(8);
    m_pages->addWidget(m_applicationsPage);

    auto *banner = new QHBoxLayout;
    m_penguin = new QLabel;
    banner->addWidget(m_penguin);
    banner->setSpacing(12);
    auto *identity = new QVBoxLayout;
    identity->setSpacing(2);
    m_banner = plainLabel(tr("Linux"));
    m_banner->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    identity->addWidget(m_banner);
    m_system = plainLabel(tr("Reading system information…"));
    m_system->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    identity->addWidget(m_system);
    banner->addLayout(identity, 1);
    m_pageLayout->addLayout(banner);
    m_pageLayout->addWidget(m_pages, 1);

    m_systemInfo = new QGroupBox(tr("System Information"));
    m_fields = new QGridLayout(m_systemInfo);
    m_fields->setHorizontalSpacing(16);
    m_fields->setVerticalSpacing(4);
    for (int col = 0; col < 3; ++col) {
        m_fields->setColumnStretch(col, 1);
    }

    // Hardware scaffold before the first paint (#8): Processor (its two count
    // lines exist but stay hidden unless ShowProcessorCounts) + one GPU
    // column, above the memory row.
    m_cpuCaption = plainLabel(tr("Processor"));
    m_fields->addWidget(m_cpuCaption, 0, 0);
    auto *cpuCell = new QVBoxLayout;
    cpuCell->setContentsMargins(0, 0, 0, 0);
    cpuCell->setSpacing(1);
    m_cpuValue = plainLabel(tr("Reading…"));
    m_cpuValue->setAccessibleName(tr("Processor"));
    m_cpuValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_cpuCounts = plainLabel(tr("Reading…"));
    m_cpuCounts->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_cpuFavored = plainLabel(u" "_s);
    m_cpuFavored->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_cpuCounts->setVisible(ShowProcessorCounts);
    m_cpuFavored->setVisible(ShowProcessorCounts);
    cpuCell->addWidget(m_cpuValue);
    cpuCell->addWidget(m_cpuCounts);
    cpuCell->addWidget(m_cpuFavored);
    m_fields->addLayout(cpuCell, 1, 0, Qt::AlignTop);

    auto *firstGpuCaption = plainLabel(tr("GPU"));
    auto *firstGpuValue = plainLabel(tr("Reading…"));
    firstGpuValue->setAccessibleName(tr("GPU"));
    firstGpuValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_fields->addWidget(firstGpuCaption, 0, 1);
    m_fields->addWidget(firstGpuValue, 1, 1, Qt::AlignTop);
    m_gpuCaptions.append(firstGpuCaption);
    m_gpuValues.append(firstGpuValue);

    m_fields->setRowMinimumHeight(2, 4);
    m_memoryRow = 3;
    m_total = memoryField(m_fields, m_memoryRow, 0, tr("Total RAM"), m_memoryCaptions);
    m_available = memoryField(m_fields, m_memoryRow, 1, tr("Available RAM"), m_memoryCaptions);
    m_swap = memoryField(m_fields, m_memoryRow, 2, tr("Virtual Memory"), m_memoryCaptions);
    m_swap->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_boldLabels = {m_total, m_available, m_swap, m_cpuValue, firstGpuValue};
    appLayout->addWidget(m_systemInfo);

    m_appsNotice = new QLabel;
    m_appsNotice->setObjectName(u"appsNotice"_s);
    m_appsNotice->setTextFormat(Qt::PlainText);
    m_appsNotice->setWordWrap(true);
    m_appsNotice->hide();
    appLayout->addWidget(m_appsNotice);

    m_apps = new ApplicationsView(this);
    m_apps->setAccessibleName(tr("Running Applications"));
    m_apps->setRootIsDecorated(false);
    m_apps->setItemsExpandable(false);
    m_apps->setUniformRowHeights(true);
    m_apps->setAlternatingRowColors(true);
    m_apps->setSelectionMode(QAbstractItemView::SingleSelection);
    m_apps->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_apps->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_apps->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_apps->setIconSize(QSize(IconSize, IconSize));
    m_model = new ApplicationMemoryModel(m_apps);
    m_apps->setModel(m_model);
    m_apps->setItemDelegateForColumn(Share, new ShareDelegate(m_apps));
    auto *header = m_apps->header();
    header->setStretchLastSection(false);
    // Application fills the rest of the row, sized by fitColumns() when the
    // viewport resizes. QHeaderView::Stretch does the same through a 0 ms
    // timer, so every width change painted the table twice (old, then new
    // column widths). See docs/PERFORMANCE.md, 2026-12-02.
    header->setSectionResizeMode(Application, QHeaderView::Fixed);
    header->setSectionResizeMode(Cpu, QHeaderView::Fixed);
    header->setSectionResizeMode(Memory, QHeaderView::Fixed);
    header->setSectionResizeMode(Share, QHeaderView::Fixed);
    // Clicking Application, CPU or Memory sorts; clicking the Share heading
    // switches it between RAM and CPU (user, 2026-12-02).
    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setSortIndicator(m_model->sortColumn(), m_model->sortOrder());
    connect(header, &QHeaderView::sectionClicked, this, &AboutWindow::headerClicked);
    appLayout->addWidget(m_apps, 1);
    m_sizeGrip = new QSizeGrip(this);
    m_pageLayout->addWidget(m_sizeGrip, 0, Qt::AlignTrailing);
    m_overlay = new QWidget(this);
    m_overlay->hide();
    // Takes the focus a click on it gives, so the window itself (in the Tab
    // chain for its shortcuts) never gets focus from that click (#54).
    m_overlay->setFocusPolicy(Qt::ClickFocus);
    m_overlay->installEventFilter(this);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), m_overlay);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, [this] { closeOverlay(); });
    connect(m_rail->toggle, &QToolButton::clicked, this, &AboutWindow::toggleRail);
    connect(m_rail->list, &QListWidget::currentRowChanged, this, qOverload<int>(&AboutWindow::selectPage));
    connect(m_rail->list, &QListWidget::itemClicked, this, [this] { closeOverlay(); });
    connect(m_rail->list, &QListWidget::itemActivated, this, [this] { closeOverlay(); });
    connect(KIconLoader::global(), &KIconLoader::iconChanged, m_rail, &NavigationRail::reloadIcons);
    createWindowActions();
    connect(m_rail->settings, &QToolButton::clicked, this, [this] {
        m_rail->settings->setFocus();
        openSettingsMenu();
    });
    auto *settingsShortcut = new QShortcut(QKeySequence(Qt::Key_F10), this);
    settingsShortcut->setAutoRepeat(false);
    connect(settingsShortcut, &QShortcut::activated, this, &AboutWindow::openSettingsMenu);
    connect(m_apps->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &AboutWindow::updateApplicationActions);
    setFocusPolicy(Qt::StrongFocus);
    setFocus(Qt::OtherFocusReason);

    connect(&m_watcher, &QFutureWatcher<Refresh>::finished, this, &AboutWindow::updateDisplay);
    // On a thread that nobody waits for: PATH can have a folder on a drive that
    // doesn't answer.
    if (!desktopName(m_paths).isEmpty()) {
        connect(&m_desktopVersion, &QFutureWatcherBase::finished, this, [this] {
            if (m_machine && !m_machineUiPending) {
                showDesktop();
                scheduleLayout(false); // The label itself (#743).
            }
        });
        m_desktopVersion.setFuture(Detached::run("ptm-desktop", [paths = m_paths, stop = m_desktopStop.get_token()] {
            return desktopVersion(paths, stop);
        }));
    }
    m_timer = new QTimer(this);
    m_timer->setInterval(MemoryCollector::SampleInterval);
    connect(m_timer, &QTimer::timeout, this, &AboutWindow::refresh);
    m_banner->installEventFilter(this);
    registerElidedLabel(m_system);
    registerElidedLabel(m_swap);
    registerElidedLabel(m_cpuValue, tr("Reading…"));
    registerElidedLabel(m_cpuCounts, tr("Reading…"));
    registerElidedLabel(m_cpuFavored, u" "_s);
    registerElidedLabel(firstGpuValue, tr("Reading…"));
    m_apps->viewport()->installEventFilter(this);
    updateLayout();
    m_openingSize = QSize(minimumWidth(), targetHeightForFourRows());
    resize(m_openingSize); // Opens collapsed at natural width with room for at least four table rows.
}

void AboutWindow::selectPage(int row)
{
    if (row >= 0 && row < m_rail->list->count())
        selectPage(static_cast<Page>(row));
}

void AboutWindow::selectPage(Page page)
{
    const QSignalBlocker blocker(m_rail->list);
    m_rail->list->setCurrentRow(int(page));
    if (page != m_page) {
        if (m_settingsMenu)
            static_cast<SettingsMenu *>(m_settingsMenu)->dismissForPageChange();
        if (m_page == Page::Cpu)
            m_cpuPage->setHistoryFrozen(false);
        if (m_page == Page::Memory)
            m_memoryPage->setHistoryFrozen(false);
        if (m_page == Page::Gpu) {
            m_gpuPage->stop(true);
            leaveCard(m_gpuStore.selected());
            m_gpuPending = false;
        }
        if (m_page == Page::Network)
            m_networkPage->detachHistory();
        if (m_page == Page::Disk)
            m_diskPage->detachHistory();
        m_page = page;
        m_processKeepPending = false;
        m_memoryReopenPending = page == Page::Memory;
        QWidget *selected = m_applicationsPage;
        switch (page) {
        case Page::Processes:
            if (!m_processPage) {
                m_processPage = new ProcessPage;
                m_processPage->setActions([this] {
                    return m_endTaskSource ? *m_endTaskSource : systemEndTaskSource(m_paths, m_appReader);
                }, [this] { quit(); });
                connect(m_processPage, &ProcessPage::actionRefreshRequested, this, &AboutWindow::refreshProcessesAfterAction);
                connect(KIconLoader::global(), &KIconLoader::iconChanged, m_processPage, &ProcessPage::reloadIcons);
                m_pages->addWidget(m_processPage);
                showProcessNotice(); // There may be something to say already.
            }
            selected = m_processPage;
            m_processEntryPending = true;
            m_resetPowerOnNextSample = true;
            updateSampling(true);
            break;
        case Page::Cpu:
            if (!m_cpuPage) {
                m_cpuPage = new CpuPage(nullptr, &m_cpuHistory);
                connect(m_cpuPage, &CpuPage::coreViewChanged, this, &AboutWindow::changeCpuView);
                m_pages->addWidget(m_cpuPage);
            }
            selected = m_cpuPage;
            // Let the worker seed while Qt lays out and shows the CPU page.
            updateSampling(true);
            if (pageInterval(Page::Cpu) == PageInterval::Paused) {
                m_cpuPage->setMachine(m_machine ? &*m_machine : nullptr);
                if (!m_cpuHistory.isEmpty())
                    m_cpuPage->showHistoryThrough(m_cpuHistory.last().timeMs);
            } else if (m_samplingCadence) {
                updateCpuPage(nullptr, false);
            }
            break;
        case Page::Memory:
            if (!m_memoryPage) {
                m_memoryPage = new MemoryPage(m_memoryHistory);
                m_pages->addWidget(m_memoryPage);
            }
            selected = m_memoryPage;
            m_resetPowerOnNextSample = true;
            updateSampling(true);
            break;
        case Page::Gpu:
            if (!m_gpuPage) {
                m_gpuPage = new GpuPage(m_gpuStore);
                m_pages->addWidget(m_gpuPage);
                connect(m_gpuPage, &GpuPage::cardChanged, this, [this](int previous) {
                    if (m_settingsMenu)
                        static_cast<SettingsMenu *>(m_settingsMenu)->dismissForPageChange();
                    leaveCard(previous);
                    if (m_samplingCadence && m_page == Page::Gpu) {
                        m_gpuStore.resume(m_gpuStore.selected(), cpuHistoryTimeMs());
                        m_gpuPage->applyChoice();
                    }
                    m_gpuPending = true;
                    refreshGpu();
                });
            }
            selected = m_gpuPage;
            m_resetPowerOnNextSample = true;
            updateSampling(true);
            break;
        case Page::Disk:
            if (!m_diskPage) {
                m_diskPage = new DiskPage(m_diskStore);
                connect(m_diskPage, &DiskPage::selectionChanged, this, [this] {
                    expireDiskDetails();
                    lookAtDisks(true);
                });
                m_pages->addWidget(m_diskPage);
            }
            selected = m_diskPage;
            m_resetPowerOnNextSample = true;
            updateSampling(true);
            break;
        case Page::Network:
            if (!m_networkPage) {
                m_networkPage = new NetworkPage(m_networkStore);
                m_pages->addWidget(m_networkPage);
            }
            selected = m_networkPage;
            m_resetPowerOnNextSample = true;
            updateSampling(true);
            break;
        case Page::Applications:
            m_resetPowerOnNextSample = true;
            m_model->setCpuMeasuring(true);
            break;
        }
        m_pages->setCurrentWidget(selected);
        if (page == Page::Applications)
            updateSampling(true);
        updateApplicationActions();
    }
    closeOverlay();
    if (page == Page::Applications)
        fitText();
}

void AboutWindow::fitRail()
{
    if (!m_rail->folded && width() < m_foldThreshold) {
        m_rail->setFolded(true);
    } else if (!m_overlay->isHidden() && width() >= m_foldThreshold) {
        // Opened by hand, so it stays open, docked, once there's room (#55).
        closeOverlay();
        m_manualFold = false;
        m_rail->setFolded(false);
    } else if (m_rail->folded && !m_manualFold && width() > m_foldThreshold + 16) {
        closeOverlay();
        m_rail->setFolded(false);
    }
}

void AboutWindow::toggleRail()
{
    if (!m_overlay->isHidden()) {
        closeOverlay();
    } else if (!m_rail->folded) {
        m_manualFold = true;
        m_rail->setFolded(true);
    } else if (width() >= m_foldThreshold) {
        m_manualFold = false;
        m_rail->setFolded(false);
    } else {
        m_overlay->setGeometry(rect());
        m_rail->panel->setParent(m_overlay);
        m_rail->panel->setEdge(true);
        m_rail->fitPanel();
        m_rail->showNames(true);
        m_rail->panel->show();
        m_overlay->show();
        m_overlay->raise();
        m_rail->list->setFocus();
        // The overlay isn't modal: Tab would reach the covered page (#53).
        // Focus going anywhere outside the panel closes it and stays there,
        // also on the window itself (#54). A click on the overlay focuses
        // the overlay first; the event filter then closes it, restoring
        // focus. Losing activation (now == nullptr) closes it with focus
        // back on the toggle for when the window comes back.
        m_overlayFocus = connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
            // A popup borrows focus from the rail. Ignore that handoff, but
            // keep closing on real focus changes into the rest of the window.
            if (m_settingsMenu && static_cast<SettingsMenu *>(m_settingsMenu)->containsFocus(now)) {
                return;
            }
            if (now != m_overlay && !m_rail->panel->isAncestorOf(now)) {
                closeOverlay(!now);
            }
        });
    }
}

void AboutWindow::closeOverlay(bool restoreFocus)
{
    if (m_overlay->isHidden()) {
        return;
    }
    disconnect(m_overlayFocus);
    m_overlay->hide();
    m_rail->panel->setParent(m_rail);
    m_rail->panel->setEdge(false);
    m_rail->fitPanel();
    m_rail->showNames(false);
    m_rail->panel->show();
    if (m_settingsMenu && m_settingsMenu->isVisible())
        m_settingsMenu->hide();
    if (restoreFocus) {
        m_rail->toggle->setFocus();
    }
}

void AboutWindow::createWindowActions()
{
    m_quit = addAction(tr("Quit"), QKeySequence(Qt::CTRL | Qt::Key_Q), this, &AboutWindow::quit);
    addAction(tr("Applications"), QKeySequence(ApplicationsPageShortcut), this, [this] { selectPage(Page::Applications); });
    addAction(tr("Processes"), QKeySequence(ProcessesPageShortcut), this, [this] { selectPage(Page::Processes); });
    addAction(tr("CPU"), QKeySequence(CpuPageShortcut), this, [this] { selectPage(Page::Cpu); });
    addAction(tr("Memory"), QKeySequence(MemoryPageShortcut), this, [this] { selectPage(Page::Memory); });
    addAction(tr("Disk"), QKeySequence(DiskPageShortcut), this, [this] { selectPage(Page::Disk); });
    addAction(tr("GPU"), QKeySequence(GpuPageShortcut), this, [this] { selectPage(Page::Gpu); });
    addAction(tr("Network"), QKeySequence(NetworkPageShortcut), this, [this] { selectPage(Page::Network); });
    m_preferencesAction = addAction(tr("Preferences…"), this, [this] {
        if (!m_preferences) {
            m_preferences = new Preferences(this, ensurePrivAction());
            m_preferences->policyRead = [this](ClockSupport cpu, std::optional<int> live) {
                const bool changed = !m_clockPolicy.observed || m_clockPolicy.support != cpu || m_clockPolicy.live != live;
                m_clockPolicy.observe(cpu, live);
                if (changed && m_countersWanted) {
                    updateCountersWanted(true);
                    // This generation starts with a fresh independent observation.
                    m_clockPolicy.observed = true;
                    restartSampling(false);
                }
            };
            m_preferences->preciseChanged = [this](bool enabled) {
                auto next = settings();
                next.precise = enabled;
                applySettings(next);
                saveSettings();
            };
            m_preferences->intervalChanged = [this](PageInterval rate) {
                if (m_precise && rate != m_defaultInterval) {
                    auto next = settings();
                    next.interval = rate;
                    applySettings(next);
                    saveSettings();
                }
            };
            m_preferences->recordChanged = [this](const RecordGraphs &record) {
                if (m_precise && record != m_record) {
                    auto next = settings();
                    next.record = record;
                    applySettings(next);
                    saveSettings();
                }
            };
            m_preferences->retrySave = [this] { saveSettings(); };
        }
        m_preferences->setClockState(m_precise, m_counterAccess, m_counterStatus, m_saveFailed,
                                     m_clockPolicy, m_defaultInterval, m_saving, m_record);
        m_preferences->showAccess(m_paths);
    });
    m_preferencesAction->setShortcuts(QKeySequence::Preferences);
    m_preferencesAction->setAutoRepeat(false);
    m_toggleShareMetric = new QAction(tr("Show Share of CPU"), this);
    connect(m_toggleShareMetric, &QAction::triggered, this, &AboutWindow::toggleShareMetric);

    m_closeApplication = new QAction(tr("Close Application"), this);
    m_endTask = new QAction(tr("End Task"), this);
    m_closeApplication->setEnabled(false);
    m_endTask->setEnabled(false);
    connect(m_closeApplication, &QAction::triggered, this, [this] {
        if (!m_applicationMenuRow || applicationMenuTargetSelected())
            closeSelectedApplication();
    });
    connect(m_endTask, &QAction::triggered, this, [this] {
        if (!m_applicationMenuRow || applicationMenuTargetSelected())
            endSelectedApplication();
    });
}

void AboutWindow::openSettingsMenu()
{
    if (!m_settingsMenu) {
        auto *menu = new SettingsMenu(this);
        menu->setObjectName(u"settingsMenu"_s);
        m_screenshotAction = menu->addAction(tr("Take Screenshot"), this, &AboutWindow::takeScreenshot);
        menu->addAction(m_toggleShareMetric);
        m_preferencesAction->setIcon(QIcon::fromTheme(u"configure"_s));
        menu->addAction(m_preferencesAction);
        menu->addSeparator();
        menu->addAction(tr("GitHub Repository"), this, [this] {
            const auto address = u"https://github.com/orlfman/platinum-task-manager"_s;
            if (!QDesktopServices::openUrl(QUrl(address))) {
                openMessage(this, QMessageBox::Information, tr("GitHub Repository"), address);
            }
        });
        menu->addSeparator();
        menu->addAction(m_quit);
        m_settingsMenu = menu;
    }
    if (!m_settingsMenu->isVisible())
        static_cast<SettingsMenu *>(m_settingsMenu)->popupAbove(m_rail->settings);
}

void AboutWindow::openApplicationMenu(const QModelIndex &row, const QPoint &anchor)
{
    auto *selection = m_apps->selectionModel();
    if (m_applicationMenuRow || !row.isValid() || !selection->isRowSelected(row.row(), row.parent()))
        return;
    if (!m_applicationMenu) {
        auto *menu = new ApplicationsMenu(this);
        m_applicationMenu = menu;
        m_applicationMenu->addAction(m_closeApplication);
        m_applicationMenu->addAction(m_endTask);
        connect(menu, &QMenu::aboutToHide, this, [this, menu] {
            m_model->disconnect(m_applicationMenu);
            m_apps->selectionModel()->disconnect(m_applicationMenu);
            // QMenu hides before triggering the action. Keep the row pinned
            // until that input event has finished dispatching.
            QTimer::singleShot(0, menu, [menu] { menu->releaseTarget(); });
        });
    }
    m_applicationMenuRow.emplace(row);
    connect(selection, &QItemSelectionModel::selectionChanged, m_applicationMenu, [this] {
        if (!applicationMenuTargetSelected())
            dismissApplicationMenu();
    });
    connect(m_model, &QAbstractItemModel::rowsAboutToBeRemoved, m_applicationMenu,
            [this](const QModelIndex &, int first, int last) {
        const int row = m_applicationMenuRow->row();
        if (row >= first && row <= last)
            dismissApplicationMenu();
    });
    // Moves and sorts preserve the pinned app through its persistent index.
    connect(m_model, &QAbstractItemModel::modelAboutToBeReset, m_applicationMenu, [this] { dismissApplicationMenu(); });
    m_applicationMenu->popup(anchor);
}

void AboutWindow::dismissApplicationMenu()
{
    // Preserve the guard for any action already on its way out of the popup.
    *m_applicationMenuRow = QPersistentModelIndex();
    m_applicationMenu->hide();
}

bool AboutWindow::applicationMenuTargetSelected() const
{
    const auto &row = *m_applicationMenuRow;
    return row.isValid() && m_apps->selectionModel()->isRowSelected(row.row(), row.parent());
}

void AboutWindow::headerClicked(int section)
{
    if (section == Share) {
        toggleShareMetric();
    } else if (section == m_model->sortColumn()) {
        m_model->setSort(section, m_model->sortOrder() == Qt::AscendingOrder ? Qt::DescendingOrder
                                                                             : Qt::AscendingOrder);
    } else {
        m_model->setSort(section, ApplicationMemoryModel::defaultSortOrder(section));
    }
    // QHeaderView flips its own indicator on any click (Share included) before
    // this runs; put it back on the column that is actually sorted.
    m_apps->header()->setSortIndicator(m_model->sortColumn(), m_model->sortOrder());
    // Some styles size only the sorted section for its arrow (#43): resize
    // the columns for the new sort. A click is rare, so this costs nothing.
    scheduleLayout();
}

void AboutWindow::toggleShareMetric()
{
    const bool toCpu = m_model->shareMetric() == ApplicationMemoryModel::ShareMetric::Ram;
    m_model->setShareMetric(toCpu ? ApplicationMemoryModel::ShareMetric::Cpu
                                  : ApplicationMemoryModel::ShareMetric::Ram);
    m_toggleShareMetric->setText(toCpu ? tr("Show Share of RAM") : tr("Show Share of CPU"));
}

// The kernel and the desktop. Its version is added when it's known.
void AboutWindow::showDesktop()
{
    const auto kernel = m_machine->kernelRelease.isEmpty() ? tr("Linux") : tr("Linux %1").arg(m_machine->kernelRelease);
    auto desktop = desktopName(m_paths);
    if (m_desktopVersion.future().resultCount())
        desktop = (desktop + u' ' + m_desktopVersion.result()).trimmed();
    m_systemText = desktop.isEmpty() ? kernel : tr("%1   •   %2").arg(kernel, desktop);
    m_system->setToolTip(textTooltip(m_systemText));
    setElidedText(m_system, m_systemText);
}

void AboutWindow::takeScreenshot()
{
    if (m_screenshotPatience && !m_screenshotNotice)
        m_screenshotNotice = openMessage(this, QMessageBox::Information, tr("Take Screenshot"), tr("The last screenshot is still being saved."));
    if (m_screenshotInFlight)
        return;
    m_screenshotInFlight = true;
    if (m_settingsMenu)
        m_settingsMenu->hide();
    closeOverlay();
    auto fallback = grab().toImage();
    const auto prefix = u"Platinum Task Manager %1 "_s.arg(QDateTime::currentDateTime().toString(u"yyyy-MM-dd HH-mm-ss"_s));
    m_screenshotCapture = Screenshot::capture(*this, std::move(fallback), m_screenshotSource,
        [this, prefix](QImage image) { saveScreenshot(std::move(image), prefix); });
}

void AboutWindow::saveScreenshot(QImage image, const QString &prefix)
{
    struct SaveResult { QString path, directory, error; };
    auto *watcher = new QFutureWatcher<SaveResult>(this);
    m_screenshotPatience = new QTimer(watcher);
    m_screenshotPatience->setObjectName(u"screenshotPatience"_s);
    m_screenshotPatience->setSingleShot(true);
    connect(m_screenshotPatience, &QTimer::timeout, this, [this] {
        if (isHidden())
            return;
        if (m_screenshotNotice)
            m_screenshotNotice->close();
        m_screenshotNotice = openMessage(this, QMessageBox::Information, tr("Take Screenshot"),
            tr("The screenshot isn't saved yet. Maybe the drive with your Pictures folder doesn't answer."));
    });
    m_screenshotPatience->start(10s);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const auto [path, directory, error] = watcher->future().resultCount() ? watcher->result() : SaveResult{{}, {}, tr("The system can't start another thread.")};
        delete std::exchange(m_screenshotPatience, nullptr);
        if (m_screenshotNotice)
            m_screenshotNotice->close();
        watcher->deleteLater();
        m_screenshotCapture.reset();
        m_screenshotInFlight = false;
        if (isHidden())
            return; // Closed meanwhile (#738).
        openMessage(this, error.isEmpty() ? QMessageBox::Information : QMessageBox::Warning, tr("Take Screenshot"),
                    error.isEmpty() ? tr("Saved screenshot to %1").arg(path)
                    : directory.isEmpty() ? tr("Could not save a screenshot.\n%1").arg(error)
                                    : tr("Could not save a screenshot in %1.\n%2").arg(directory, error));
    });
    // On a thread that nobody waits for, also not Qt when the program ends (#711).
    const auto saving = Detached::run("ptm-screenshot", [image = std::move(image), prefix]() -> SaveResult {
        // Qt reads a file for this, which can also be on such a drive (#742).
        const auto directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (directory.isEmpty()) {
            return {{}, directory, tr("The Pictures directory is unavailable.")};
        }
        if (!QDir().mkpath(directory)) {
            return {{}, directory, tr("The Pictures directory could not be created.")};
        }
        // It gets its name when it's complete. The program can end before that (#735).
        QSaveFile file(QDir(directory).filePath(prefix + QUuid::createUuid().toString(QUuid::WithoutBraces) + u".png"_s));
        if (!file.open(QIODevice::WriteOnly)) {
            return {{}, directory, file.errorString()};
        }
        if (!image.save(&file, "PNG") && file.error() == QFileDevice::NoError) {
            return {{}, directory, tr("PNG encoding failed.")};
        }
        if (!file.commit()) {
            return {{}, directory, file.errorString()};
        }
        return {file.fileName(), directory, {}};
    });
    m_screenshotSaving = QFuture<void>(saving);
    watcher->setFuture(saving);
}

bool AboutWindow::canControlApplication(const QString &id) const
{
    // The rows of a stall are old, and every action would be refused.
    return !id.isEmpty() && m_appInfo.state != AppInfo::Stalled && (m_paths.root == u"/"_s
        || (m_endTaskSource && m_endTaskSource->procRoot == m_paths.path(u"proc"_s)));
}

const AppMemory *AboutWindow::selectedApplication() const
{
    if (m_page != Page::Applications)
        return nullptr;
    const auto rows = m_apps->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        return nullptr;
    }
    const auto &app = m_model->appAt(rows.front().row());
    return canControlApplication(app.id) ? &app : nullptr;
}

struct AboutWindow::CloseRequest : QObject {
    enum class Stage { Preparing, Settling, Checking, Picking, Dialogs, Waiting, Offering, Windows, Grace, Signalling };
    std::unique_ptr<ForeignClose> foreign;
    quint64 serial = 0;

    CloseRequest(AboutWindow *owner, const QString &appId, bool ownRow)
        : QObject(owner), id(appId), ownRow(ownRow)
    {
        timer.setSingleShot(true);
        timer.setTimerType(Qt::PreciseTimer);
    }

    const QString id;
    const bool ownRow;
    QString name;
    int asked = 0; // Only requests actually sent to the compositor.
    Stage stage = Stage::Preparing;
    QTimer timer;
    std::shared_ptr<const EndTargets> targets;
    QSet<int> pids;
    QSet<int> unverified; // The rest of the row when it started.
    QList<QPersistentModelIndex> windows;
    struct PendingWindow {
        QPersistentModelIndex index;
        int pid;
        QString name;
    };
    std::vector<PendingWindow> pending;
    std::shared_ptr<SignalGuard> guard;
    QObject *worker = nullptr; // The step that looks at processes.
};

QModelIndexList AboutWindow::applicationWindows(const QSet<int> &pids) const
{
    QModelIndexList windows;
    if (!m_tasks || pids.isEmpty())
        return windows;
    for (int row = 0; row < m_tasks->rowCount(); ++row) {
        const auto index = m_tasks->index(row, 0);
        if (pids.contains(index.data(m_taskPlugin->pid).toInt()))
            windows.append(index);
    }
    return windows;
}

// Windows of the app that can't be asked to close. The app can open one from a
// process that the row doesn't have yet, or that only its name connects to it.
QModelIndexList AboutWindow::unverifiedWindows(const CloseRequest &request) const
{
    QModelIndexList windows;
    if (!m_tasks || !m_tasks->rowCount())
        return windows;
    const auto *row = m_model->appById(request.id);
    for (int i = 0; i < m_tasks->rowCount(); ++i) {
        const auto index = m_tasks->index(i, 0);
        const int pid = index.data(m_taskPlugin->pid).toInt();
        if (pid == getpid() || request.pids.contains(pid))
            continue;
        const auto app = index.data(m_taskPlugin->appId).toString();
        if (request.unverified.contains(pid) || (row && row->pids.contains(QString::number(pid)))
            || !app.compare(request.id, Qt::CaseInsensitive)
            || (steamGame(request.id) && steamWindow(app.toCaseFolded()) == request.id))
            windows.append(index);
    }
    return windows;
}

void AboutWindow::updateApplicationActions()
{
    if (!m_endTask)
        return;
    const bool enabled = m_samplingCadence && !m_endingTask && selectedApplication();
    m_endTask->setEnabled(enabled);
    m_closeApplication->setEnabled(enabled);
}

void AboutWindow::createCloseWindowModel()
{
    if (!m_taskPlugin) {
        // Installed: <bindir>/../<libdir>/platinum-task-manager. Build tree: next to the executable.
        const auto appDir = QCoreApplication::applicationDirPath();
        const auto fileName = u"/libplatinum-task-manager-tasks.so"_s;
        auto pluginPath = appDir + fileName;
#ifdef PTM_PLUGIN_RELDIR
        const auto installed = QDir::cleanPath(appDir + u'/' + QString::fromUtf8(PTM_PLUGIN_RELDIR)) + fileName;
        if (QFileInfo::exists(installed))
            pluginPath = installed;
#endif
        QPluginLoader loader(m_taskPluginPathForTest.isEmpty() ? pluginPath : m_taskPluginPathForTest);
        m_taskPlugin = qobject_cast<WindowTasks *>(loader.instance());
        if (!m_taskPlugin) {
            qWarning() << loader.errorString();
            windowListLost(/*pluginFailure=*/true);
            return;
        }
    }
    auto *model = m_taskPlugin->create(this);
    // Creating a model may process events. Don't replace a newer list or
    // attach one after the waiting requests have been cancelled.
    if (m_tasks || std::ranges::none_of(m_closes, [](const CloseRequest *request) {
            return request->stage == CloseRequest::Stage::Settling;
        })) {
        if (model)
            m_taskPlugin->release(model);
        return;
    }
    if (!model) {
        windowListLost(/*pluginFailure=*/true);
        return;
    }
    m_tasks = model;

    // Connecting the function itself would build in 26 kB for the types of the
    // signals' arguments, which nothing uses (#626).
    const auto changed = [this] { closeWindowsChanged(); };
    connect(m_tasks, &QAbstractItemModel::rowsInserted, this, changed);
    connect(m_tasks, &QAbstractItemModel::rowsRemoved, this, changed);
    connect(m_tasks, &QAbstractItemModel::modelReset, this, [this] {
        if (!m_closeSettleTimer && m_taskPlugin->kind(m_tasks) == WindowTasks::Foreign)
            windowListLost();
        else
            closeWindowsChanged();
    });
    connect(m_tasks, &QAbstractItemModel::layoutChanged, this, changed);
    connect(m_tasks, &QAbstractItemModel::dataChanged, this, changed);

    m_closeWindowCount = m_tasks->rowCount();
    m_ownWindowSeen = ownWindowListed();
    m_closeSettleCap = QDeadlineTimer(CloseSettleCapMs, Qt::PreciseTimer);
    m_closeSettleTimer = new QTimer(m_tasks);
    m_closeSettleTimer->setSingleShot(true);
    m_closeSettleTimer->setTimerType(Qt::PreciseTimer);
    connect(m_closeSettleTimer, &QTimer::timeout, this, &AboutWindow::closeWindowsChanged);
    m_closeSettleTimer->start(CloseQuietMs);
}

void AboutWindow::releaseCloseWindowModel()
{
    if (auto *timer = std::exchange(m_closeSettleTimer, nullptr))
        timer->stop();
    if (auto *model = std::exchange(m_tasks, nullptr)) {
        model->disconnect(this);
        m_taskPlugin->release(model); // May be inside its own signal or closeWindow().
    }
}

bool AboutWindow::ownWindowListed() const
{
    if (!m_tasks)
        return false;
    if (m_taskPlugin->kind(m_tasks) == WindowTasks::Foreign) {
        bool own = false;
        for (int row = 0; row < m_tasks->rowCount(); ++row) {
            const auto index = m_tasks->index(row, 0);
            if (index.data(WindowTasks::Incomplete).toBool()) {
                if (m_closeSettleTimer)
                    return false;
                continue;
            }
            own |= index.data(m_taskPlugin->appId).toString().compare(TaskManagerId, Qt::CaseInsensitive) == 0;
        }
        return own;
    }
    const int self = getpid();
    for (int row = 0; row < m_tasks->rowCount(); ++row) {
        if (m_tasks->index(row, 0).data(m_taskPlugin->pid).toInt() == self)
            return true;
    }
    return false;
}

void AboutWindow::windowListLost(bool pluginFailure)
{
    using Stage = CloseRequest::Stage;
    // All of them before anything else. One that is still being prepared goes on, so
    // it has to be able to send something later (#770).
    for (const auto *request : std::as_const(m_closes)) {
        if (request->stage != Stage::Preparing)
            request->guard->cancel();
    }
    int stopped = 0;
    bool ownRow = false, asked = false, signalling = false;
    QString appId;
    for (const auto &id : m_closes.keys()) {
        const auto *request = m_closes.value(id);
        if (request->stage == Stage::Preparing)
            continue;
        if (request->foreign && request->stage != Stage::Checking) {
            cancelClose(id);
            continue;
        }
        ++stopped;
        appId = id;
        ownRow |= request->ownRow;
        asked |= request->asked != 0;
        signalling |= request->stage == Stage::Signalling;
        cancelClose(id);
    }
    releaseCloseWindowModel(); // Preparing requests must start again with a fresh list.
    if (ownRow) {
        quit();
        return;
    }
    if (!stopped)
        return;

    auto *message = new QMessageBox(QMessageBox::Information, tr("Close Application"), QString(),
                                    QMessageBox::NoButton, this);
    // KDE's native dialog loses the Cancel default and focuses End Task (#624).
    message->setOption(QMessageBox::Option::DontUseNativeDialog);
    message->setAttribute(Qt::WA_DeleteOnClose);
    message->setTextFormat(Qt::PlainText);
    auto text = signalling
        ? tr("Close Application stopped because it can no longer see which windows are open.")
        : asked
        ? tr("Close Application can't see which windows are open, so no process was ended.")
        : tr("Close Application can't see which windows are open, so nothing was closed.");
    if (!signalling)
        text += u'\n' + tr("Save your work in the app and close it there, or use End Task.");
    if (pluginFailure)
        text += u'\n' + tr("A part of Platinum Task Manager couldn't be loaded. After a Plasma update it may have to be built again.");
    message->setText(text);
    if (stopped == 1 && !m_endingTask) {
        auto *end = message->addButton(tr("End Task"), QMessageBox::DestructiveRole);
        auto *cancel = message->addButton(QMessageBox::Cancel);
        message->setDefaultButton(cancel);
        message->setEscapeButton(cancel);
        connect(message, &QDialog::finished, this, [this, message, end, appId] {
            if (message->clickedButton() != end)
                return;
            if (m_appInfo.state == AppInfo::Stalled) // Since the question came up.
                showAppsUnavailable(tr("End Task"));
            else
                endApplication(appId);
        });
    } else {
        message->setStandardButtons(QMessageBox::Ok);
    }
    message->open();
}

void AboutWindow::closeWindowsChanged()
{
    if (m_taskPlugin->kind(m_tasks) == WindowTasks::Unavailable) {
        windowListLost();
        return;
    }
    const bool listed = ownWindowListed();
    if (m_closeSettleTimer) {
        // A late PID can be the first evidence of a working list. Neither
        // further data changes nor repeated samples extend the quiet period.
        const bool firstSight = listed && !m_ownWindowSeen;
        m_ownWindowSeen |= listed;
        const int count = m_tasks->rowCount();
        const auto remaining = m_closeSettleCap.remainingTime();
        if (remaining > 0 && (firstSight || count != m_closeWindowCount)) {
            m_closeWindowCount = count;
            m_closeSettleTimer->start(int(std::min<qint64>(CloseQuietMs, remaining)));
        }
        if (m_closeSettleTimer->isActive())
            return;
        if (!listed && remaining > 0) {
            m_closeSettleTimer->start(int(remaining));
            return;
        }
        if (!listed) {
            windowListLost();
            return;
        }
        std::exchange(m_closeSettleTimer, nullptr)->deleteLater();
        for (const auto &id : m_closes.keys()) {
            auto *request = m_closes.value(id);
            if (request && request->stage == CloseRequest::Stage::Settling)
                startClosingWindows(request);
        }
        return;
    }
    if (!listed) {
        windowListLost();
        return;
    }

    using Stage = CloseRequest::Stage;
    for (const auto &id : m_closes.keys()) {
        auto *request = m_closes.value(id);
        if (request && request->foreign) {
            if (!m_model->appById(id)) {
                cancelClose(id);
                continue;
            }
            if (request->stage != Stage::Checking) {
                request->foreign->update(m_tasks);
                if (request->foreign->later && request->stage >= Stage::Waiting)
                    cancelClose(id);
            }
            continue;
        }
        if (!request || request->stage < Stage::Windows)
            continue;
        // Any new window of the app counts, even one that can't be asked and
        // closes again before the next deadline.
        const auto windows = applicationWindows(request->pids) + unverifiedWindows(*request);
        if (request->stage == Stage::Windows && windows.isEmpty()) {
            advanceClose(request);
            continue;
        }
        if (std::ranges::any_of(windows, [request](const auto &index) {
            return request->stage != Stage::Windows || !request->windows.contains(QPersistentModelIndex(index));
        })) {
            cancelClose(id);
        }
    }
}

void AboutWindow::closeSelectedApplication()
{
    const auto *app = selectedApplication();
    if (!app || m_endingTask)
        return;

    const bool ownRow = app->id == TaskManagerId && app->pids.contains(QString::number(getpid()));
    if (m_tasks && m_taskPlugin->kind(m_tasks) == WindowTasks::Foreign)
        cancelAllCloses();
    else
        cancelClose(app->id);
    if (ownRow && app->pids.size() == 1) {
        quit();
        return;
    }

    auto *request = new CloseRequest(this, app->id, ownRow);
    request->serial = ++m_closeSerial;
    m_closes.insert(request->id, request);
    if (!m_closeSignals)
        m_closeSignals.emplace();
    request->guard = std::make_shared<SignalGuard>(m_closeSignals->get_token());
    connect(&request->timer, &QTimer::timeout, request, [this, request] { advanceClose(request); });
    const auto displays = currentGraphicalDisplays();
    const auto source = m_endTaskSource ? *m_endTaskSource : systemEndTaskSource(m_paths, m_appReader);
    closeStep(request, [app = *app, displays, source, stop = request->guard->stop()] {
        return prepareEndTask(app, displays, source, stop);
    }, [this, request, name = app->name, row = app->pids](std::shared_ptr<const EndTargets> targets) {
        // Nothing only after a cancelled preparation, which has no result.
        Q_ASSERT(targets);
        request->targets = targets;
        if (closeRefused(request))
            return;
        if (!request->ownRow && !endTargetCount(*targets)) {
            cancelClose(request->id);
            showNoVerifiedTargets(tr("Close Application"), name, *targets);
            return;
        }
        request->pids = otherTargetPids(*targets);
        request->name = name;
        for (const auto &pid : row) {
            if (const int number = pid.toInt(); number != getpid() && !request->pids.contains(number))
                request->unverified.insert(number);
        }
        request->stage = CloseRequest::Stage::Settling;
        if (!m_tasks)
            createCloseWindowModel();
        else if (!m_closeSettleTimer)
            startClosingWindows(request);
    });
}

void AboutWindow::startClosingWindows(CloseRequest *request)
{
    using Stage = CloseRequest::Stage;
    if (closeRefused(request))
        return;
    if (m_taskPlugin->kind(m_tasks) == WindowTasks::Foreign) {
        preparePicker(request);
        return;
    }
    if (request->stage == Stage::Settling && needsWindowRecheck(*request->targets)) {
        request->stage = Stage::Checking;
        closeStep(request, [targets = request->targets] { return recheckWindowPids(*targets); },
                  [this, request](const QSet<int> &kept) {
            if (closeRefused(request))
                return;
            request->unverified.unite(request->pids - kept);
            request->pids = kept;
            if (kept.isEmpty() && !request->ownRow) {
                cancelClose(request->id);
                return;
            }
            startClosingWindows(request);
        });
        return;
    }
    if (!ownWindowListed()) {
        windowListLost();
        return;
    }
    const auto id = request->id;
    QList<QPersistentModelIndex> windows;
    for (const auto &window : applicationWindows(request->pids))
        windows.append(window);
    const auto targets = request->targets;
    if (!request->ownRow) {
        request->stage = CloseRequest::Stage::Windows;
        request->windows = windows;
        for (const auto &window : unverifiedWindows(*request))
            request->windows.append(window); // It can go along with the others.
        if (!windows.isEmpty())
            request->timer.start(CloseWindowsMs);
    }
    if (!windows.isEmpty() && (steamClientId(id) || steamGame(id))) {
        // Snapshot the whole list before the first request can change it.
        request->pending.reserve(windows.size());
        for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
            if (it->data(m_taskPlugin->closable).toBool())
                request->pending.push_back({*it, it->data(m_taskPlugin->pid).toInt(),
                                            it->data(m_taskPlugin->appId).toString()});
        }
        checkSteamWindow(request);
        return;
    }
    for (const auto &window : windows) {
        // The model may change in response to a request. A dead pidfd
        // also disqualifies a window that now uses the old numeric PID.
        if (m_closes.value(id) != request)
            return;
        if (!ownWindowListed()) {
            windowListLost();
            return;
        }
        if (window.isValid() && window.data(m_taskPlugin->closable).toBool()
            && request->pids.contains(window.data(m_taskPlugin->pid).toInt())
            && isLiveTarget(*targets, window.data(m_taskPlugin->pid).toInt())) {
            // Right before it, because looking at the window can take a moment.
            if (closeRefused(request))
                return;
            ++request->asked;
            m_taskPlugin->closeWindow(m_tasks, window);
        }
    }
    if (m_closes.value(id) != request)
        return;
    if (request->ownRow) {
        cancelClose(request->id);
        quit();
    } else if (request->stage == CloseRequest::Stage::Windows && applicationWindows(request->pids).isEmpty()
               && (!request->asked || unverifiedWindows(*request).isEmpty())) {
        advanceClose(request);
    }
}

void AboutWindow::checkSteamWindow(CloseRequest *request)
{
    if (request->pending.empty() || request->stage != CloseRequest::Stage::Windows)
        return;
    const auto next = std::move(request->pending.back());
    request->pending.pop_back();
    const auto id = request->id;
    auto name = next.name.toCaseFolded();
    if (name.endsWith(u".desktop"))
        name.chop(8);
    const auto game = steamWindow(name);
    // A PID alone cannot resolve conflicting client and game window IDs.
    // Native games need not have a numeric window name.
    if ((steamClientId(id) && name != id.toCaseFolded())
        || (steamGame(id) && (steamClientId(name) || (!game.isEmpty() && game != id)))) {
        cancelClose(id);
        return;
    }
    closeStep(request, [targets = request->targets] { return recheckWindowPids(*targets); },
              [this, request, next, id](const QSet<int> &kept) {
        const bool verified = kept.contains(next.pid);
        const auto &window = next.index;
        if (request->stage != CloseRequest::Stage::Windows || closeRefused(request))
            return;
        if (!verified || !ownWindowListed() || !window.isValid()
            || window.data(m_taskPlugin->pid).toInt() != next.pid
            || window.data(m_taskPlugin->appId).toString() != next.name
            || !window.data(m_taskPlugin->closable).toBool() || !isLiveTarget(*request->targets, next.pid)) {
            cancelClose(id);
            return;
        }
        if (closeRefused(request))
            return;
        ++request->asked;
        m_taskPlugin->closeWindow(m_tasks, window);
        if (m_closes.value(id) == request)
            checkSteamWindow(request);
    });
}

void AboutWindow::preparePicker(CloseRequest *request)
{
    if (request->serial != m_closeSerial || !m_model->appById(request->id)) {
        cancelClose(request->id);
        return;
    }
    if (request->ownRow) {
        cancelClose(request->id);
        quit();
        return;
    }
    request->stage = CloseRequest::Stage::Checking;
    request->foreign = std::make_unique<ForeignClose>();
    request->foreign->appRole = m_taskPlugin->appId;
    closeStep(request, [apps = m_appReader, id = request->id] { return apps->windowNames(id); },
              [this, request](const std::optional<QHash<QString, QString>> &names) {
        if (closeRefused(request))
            return;
        if (!names) { // The reader was busy with others for too long.
            cancelClose(request->id);
            showAppsUnavailable(tr("Close Application"));
            return;
        }
        request->foreign->names = *names;
        showPicker(request);
    });
}

void AboutWindow::noGameWindows(CloseRequest *request)
{
    const auto name = request->name;
    cancelClose(request->id);
    openMessage(this, QMessageBox::Information, tr("Close Application"),
                tr("%1 has no open windows. If it stays running, you can use End Task.").arg(name));
}

void AboutWindow::showPicker(CloseRequest *request)
{
    if (std::ranges::none_of(request->pids, [&](int pid) { return isLiveTarget(*request->targets, pid); })) {
        cancelClose(request->id);
        return;
    }
    auto &picker = *request->foreign;
    for (int row = 0; row < m_tasks->rowCount(); ++row) {
        if (m_tasks->index(row, 0).data(WindowTasks::Incomplete).toBool()) {
            windowListLost();
            return;
        }
    }
    picker.snapshot(m_tasks);
    const bool desktop = m_paths.drawsDesktop(request->id);
    const bool game = steamGame(request->id);
    if (picker.choices.isEmpty()) {
        if (game) {
            noGameWindows(request);
        } else if (desktop) {
            cancelClose(request->id);
            openMessage(this, QMessageBox::Information, tr("Close Application"),
                        tr("PCManFM-Qt has no open windows. It keeps running because it also draws the desktop."));
        } else {
            offerQuit(request);
        }
        return;
    }
    request->stage = CloseRequest::Stage::Picking;
    auto *dialog = picker.picker(this, request->name, desktop || game);
    connect(dialog, &QDialog::finished, request, [this, request, desktop, game](int result) {
        request->foreign->question.clear();
        if (result != QDialog::Rejected && closeRefused(request))
            return;
        auto &picker = *request->foreign;
        bool selected = false;
        for (int i = 0; i < picker.ticks->count(); ++i) {
            picker.choices[i].chosen = picker.ticks->item(i)->checkState() == Qt::Checked;
            selected |= picker.choices[i].chosen;
        }
        if (result == QDialog::Accepted && selected)
            askSelected(request, true);
        else if (result == ForeignClose::NoneOfThese && !selected && !desktop && !game && !picker.later)
            offerQuit(request);
        else
            cancelClose(request->id);
    });
    dialog->open();
}

void AboutWindow::askSelected(CloseRequest *request, bool dialogs)
{
    using Stage = CloseRequest::Stage;
    auto &picker = *request->foreign;
    const auto id = request->id;
    request->stage = Stage::Dialogs;
    picker.update(m_tasks);
    for (const auto &choice : std::as_const(picker.choices)) {
        if (m_closes.value(id) != request)
            return;
        if (!choice.chosen || bool(choice.parent) != dialogs)
            continue;
        if (!ownWindowListed() || !choice.index.isValid() || choice.changed
            || choice.index.data(WindowTasks::Incomplete).toBool())
            continue;
        if (closeRefused(request))
            return;
        ++request->asked;
        picker.delayed |= dialogs;
        m_taskPlugin->closeWindow(m_tasks, choice.index);
    }
    if (m_closes.value(id) != request)
        return;
    if (dialogs && picker.delayed) {
        request->timer.start(600);
    } else if (dialogs) {
        askSelected(request, false);
    } else if (steamGame(id)) {
        cancelClose(id);
    } else {
        request->stage = Stage::Waiting;
        request->timer.start(picker.delayed ? 3400 : 4000);
    }
}

void AboutWindow::offerQuit(CloseRequest *request)
{
    if (steamGame(request->id)) {
        cancelClose(request->id);
        return;
    }
    if (closeRefused(request))
        return;
    // An omitted PID is not covered by a pidfd. Only definite absence lets
    // us offer a signal to the checked subset instead of a separate End Task.
    request->stage = CloseRequest::Stage::Offering;
    const auto root = m_endTaskSource ? m_endTaskSource->procRoot : m_paths.path(u"proc"_s);
    closeStep(request, [root, skipped = request->unverified] {
        for (int pid : skipped) {
            const auto path = QFile::encodeName(QDir(root).filePath(QString::number(pid)));
            struct stat st{};
            if (::stat(path.constData(), &st) == 0 || (errno != ENOENT && errno != ESRCH))
                return true;
        }
        return false;
    }, [this, request](bool skipped) {
        if (closeRefused(request))
            return;
        const auto id = request->id;
        if (!m_model->appById(id) || m_paths.drawsDesktop(id)
            || std::ranges::none_of(request->pids, [&](int pid) { return isLiveTarget(*request->targets, pid); })) {
            cancelClose(id);
            return;
        }
        for (int row = 0; row < m_tasks->rowCount(); ++row) {
            if (m_tasks->index(row, 0).data(WindowTasks::Incomplete).toBool()) {
                cancelClose(id);
                return;
            }
        }
        auto *message = new QMessageBox(QMessageBox::Warning, tr("Close Application"), QString(),
                                        QMessageBox::NoButton, this);
        request->foreign->question = message;
        message->setOption(QMessageBox::Option::DontUseNativeDialog);
        message->setAttribute(Qt::WA_DeleteOnClose);
        message->setTextFormat(Qt::PlainText);
        if (skipped) {
            message->setText(tr("Some processes of %1 could not be verified. End Task checks again before forcing the app to end. Unsaved work may be lost.").arg(request->name));
        } else {
            const auto text = request->asked == 0
                ? tr("%1 is still running, perhaps in the system tray. Platinum Task Manager can't see whether it has another window open.")
                : request->asked == 1
                ? tr("The window closed, but %1 is still running, perhaps in the system tray.")
                : tr("The windows closed, but %1 is still running, perhaps in the system tray.");
            message->setText(text.arg(request->name) + u'\n' + tr("Ask it to quit? Unsaved work may be lost.") + gameWarning(id));
        }
        auto *action = message->addButton(skipped ? tr("End Task") : tr("Ask to Quit"), QMessageBox::DestructiveRole);
        auto *cancel = message->addButton(QMessageBox::Cancel);
        message->setDefaultButton(cancel);
        message->setEscapeButton(cancel);
        connect(message, &QDialog::finished, request, [this, request, message, action, skipped, id] {
            request->foreign->question.clear();
            if (message->clickedButton() == action && closeRefused(request))
                return;
            if (message->clickedButton() != action || !m_model->appById(id) || !ownWindowListed()
                || request->foreign->later) {
                cancelClose(id);
            } else if (skipped) {
                cancelClose(id);
                endApplication(id);
            } else {
                signalClose(request);
            }
        });
        message->open();
        cancel->setFocus();
    });
}

void AboutWindow::advanceClose(CloseRequest *request)
{
    using Stage = CloseRequest::Stage;
    if (closeRefused(request))
        return;
    // Disappearance while a pending window is being checked is not
    // permission to advance to a signal.
    if (request->stage == Stage::Windows && (request->worker || !request->pending.empty())) {
        cancelClose(request->id);
        return;
    }
    // Re-read the model at both deadlines, even if no model signal fired.
    if (!ownWindowListed()) {
        windowListLost();
        return;
    }
    if (request->foreign) {
        if (request->stage == Stage::Dialogs) {
            askSelected(request, false);
            return;
        }
        auto &picker = *request->foreign;
        picker.update(m_tasks);
        if (picker.later || m_paths.drawsDesktop(request->id)
            || std::ranges::any_of(picker.choices, [](const auto &item) { return item.index.isValid(); })) {
            cancelClose(request->id);
            return;
        }
        offerQuit(request);
        return;
    }
    if (!applicationWindows(request->pids).isEmpty()) {
        cancelClose(request->id);
        return;
    }
    // A window of the app that can't be asked to close is still open. It could be
    // asking something there, so its other processes stay.
    if (!unverifiedWindows(*request).isEmpty()) {
        const bool asked = request->asked;
        const auto name = request->name;
        cancelClose(request->id);
        if (!asked)
            showCloseRefused(name);
        return;
    }
    if (steamGame(request->id)) {
        if (request->asked)
            cancelClose(request->id);
        else
            noGameWindows(request);
        return;
    }
    if (m_paths.drawsDesktop(request->id)) {
        const bool asked = request->asked;
        cancelClose(request->id);
        if (!asked)
            openMessage(this, QMessageBox::Information, tr("Close Application"),
                        tr("PCManFM-Qt has no open windows. It keeps running because it also draws the desktop."));
        return;
    }
    if (request->stage == Stage::Windows) {
        request->windows.clear();
        request->stage = Stage::Grace;
        request->timer.start(CloseGraceMs);
        return;
    }

    Q_ASSERT(request->stage == Stage::Grace);
    // Never reintroduce a target dropped by the pre-window recheck.
    if (request->pids.size() != endTargetCount(*request->targets)) {
        cancelClose(request->id);
        return;
    }
    signalClose(request);
}

void AboutWindow::signalClose(CloseRequest *request)
{
    if (steamGame(request->id)) {
        cancelClose(request->id);
        return;
    }
    request->stage = CloseRequest::Stage::Signalling;
    closeStep(request, [targets = request->targets, guard = request->guard] {
        return signalTargets(*targets, SIGTERM, guard.get());
    }, [this, request](const EndResult &result) {
        cancelClose(request->id);
        if (result.unavailable)
            showAppsUnavailable(tr("Close Application"), {result.ended, result.failed});
    });
}

template<class Work, class Done> void AboutWindow::closeStep(CloseRequest *request, Work work, Done done)
{
    request->worker = m_applicationJobs.start(request, request->id, request->guard, std::move(work),
                                              [this, request, done = std::move(done)](auto result) {
        request->worker = nullptr;
        if (result) {
            done(std::move(*result));
            return;
        }
        // The program of a process or its command didn't come in time, or there is no
        // place for another step.
        const bool own = request->ownRow;
        const auto sent = request->guard->sent();
        cancelClose(request->id);
        if (own)
            quit();
        else
            showStepLate(tr("Close Application"), sent);
    });
}

namespace
{
// What a batch has done before it stopped, or nothing.
QString sentText(SignalGuard::Sent sent)
{
    QString text;
    if (sent.ended)
        text += AboutWindow::tr("Termination requested for %1 processes.").arg(sent.ended) + u'\n';
    if (sent.failed)
        text += AboutWindow::tr("Could not end %1 processes.").arg(sent.failed) + u'\n';
    return text;
}
}

// After a step that took too long. What has gone out by then is known (#758).
void AboutWindow::showStepLate(const QString &title, SignalGuard::Sent sent)
{
    openMessage(this, QMessageBox::Warning, title, sentText(sent) + (sent.ended || sent.failed
        ? tr("The others can't be verified right now.") : tr("The app's processes can't be verified right now.")));
}

void AboutWindow::cancelClose(const QString &id)
{
    auto *request = m_closes.take(id);
    if (!request)
        return;
    request->guard->cancel();
    if (request->foreign)
        request->foreign->dismiss();
    request->timer.stop();
    request->targets.reset();
    delete std::exchange(request->worker, nullptr); // It may be stuck. Nobody waits for it.
    request->deleteLater();

    if (m_closes.isEmpty()) {
        m_closeSignals.reset();
        releaseCloseWindowModel();
    }
}

void AboutWindow::cancelAllCloses()
{
    if (m_closeSignals)
        m_closeSignals->request_stop();
    for (const auto &id : m_closes.keys())
        cancelClose(id);
}

// For a window that closes or hides for good. Whatever End Task is doing, it asks
// nothing and sends nothing after that (#772).
void AboutWindow::cancelEndTask()
{
    if (!m_endingTask)
        return;
    m_endGuard->cancel();
    delete m_endStep; // It may be stuck. Nobody waits for it.
    delete m_endQuestion;
    m_endingTask = false;
    updateApplicationActions();
}

PrivAction *AboutWindow::ensurePrivAction()
{
    if (!m_privAction) {
        m_privAction = new PrivAction(QCoreApplication::instance());
        connect(m_privAction, &PrivAction::finished, this,
                [this](Priv::Action action, Priv::Outcome outcome, const QString &diagnostic) {
                    if (outcome == Priv::Outcome::Status0 || outcome == Priv::Outcome::Status6
                        || outcome == Priv::Outcome::Uncertain) {
                        if (action == Priv::Action::CountersOn || action == Priv::Action::CountersOff)
                            m_clockPolicy.refused.reset();
                        privilegesChanged();
                    }
                    if (m_preferences)
                        m_preferences->handleActionFinished(action, outcome, diagnostic);
                    if (m_quitAfterPrivAction) {
                        m_quitAfterPrivAction = false;
                        if (m_quitForTest) {
                            m_quitForTest();
                        } else {
                            QMetaObject::invokeMethod(this, [this] {
                                if (!isVisible() && (!m_preferences || !m_preferences->isVisible()))
                                    QCoreApplication::quit();
                            }, Qt::QueuedConnection);
                        }
                    }
                });
    }
    return m_privAction;
}

void AboutWindow::deferQuitForPrivAction()
{
    cancelAllCloses();
    cancelEndTask();
    m_quitAfterPrivAction = true;
    m_openForSampling = false;
    updateSampling();
    if (m_preferences)
        m_preferences->hide();
    hide();
    m_privAction->notifyFinishing();
}

void AboutWindow::quit()
{
    if (m_privAction && m_privAction->isRunning()) {
        deferQuitForPrivAction();
        return;
    }
    if (m_quitForTest)
        m_quitForTest();
    else
        close();
}

void AboutWindow::closeEvent(QCloseEvent *event)
{
    if (m_privAction && m_privAction->isRunning()) {
        event->ignore();
        deferQuitForPrivAction();
        return;
    }
    m_openForSampling = false;
    updateSampling();
    cancelAllCloses();
    cancelEndTask();
    if (m_preferences)
        m_preferences->close();
    QWidget::closeEvent(event);
}

void AboutWindow::showCloseRefused(const QString &name)
{
    openMessage(this, QMessageBox::Information, tr("Close Application"),
                tr("%1 is still open. Its window belongs to a process that could not be verified in this session.").arg(name));
}

bool AboutWindow::closeRefused(CloseRequest *request)
{
    if (!request->targets || targetsAvailable(*request->targets))
        return false;
    const bool own = request->ownRow;
    cancelClose(request->id);
    if (own)
        quit(); // Needs no other information.
    else
        showAppsUnavailable(tr("Close Application"));
    return true;
}

namespace
{
// A path can be long, and has no spaces to wrap at.
QString shortPath(const QString &path)
{
    constexpr qsizetype most = 60;
    return path.size() <= most ? path : path.first(most / 2 - 1) + u'…' + path.last(most / 2);
}
}

// Also in the middle of a batch (#765).
void AboutWindow::showAppsUnavailable(const QString &title, SignalGuard::Sent sent)
{
    const auto file = shortPath(m_appReader->unreadableFile());
    openMessage(this, QMessageBox::Warning, title,
                sentText(sent) + (file.isEmpty() ? (sent.ended || sent.failed ? tr("The others can't be verified right now.")
                                                                              : tr("The app's processes can't be verified right now."))
                                : tr("The app's processes can't be verified right now, because this file can't be read:\n%1").arg(file))
                    + u"\n\n"_s + tr("You can still end a single process on the Processes page."));
}

void AboutWindow::showAppInfo(const AppInfo &info)
{
    if (m_appInfo == info)
        return;
    m_appInfo = info;
    const auto file = shortPath(info.file);
    const auto apps = info.state == AppInfo::Current ? QString()
        : info.state == AppInfo::Stalled ? tr("Running apps can't be shown or updated right now, because information about installed apps isn't available.")
        : info.state == AppInfo::Old ? tr("The list of installed apps may be out of date. This file can't be read: %1").arg(file)
        : tr("Running apps can't be shown or updated. This file can't be read: %1").arg(file);
    m_appsNotice->setText(apps);
    m_appsNotice->setToolTip(info.file.isEmpty() ? QString() : textTooltip(info.file));
    m_appsNotice->setVisible(!apps.isEmpty());
    showProcessNotice();
    updateApplicationActions();
    scheduleLayout(false);
}

void AboutWindow::showProcessNotice()
{
    if (!m_processPage)
        return;
    if (m_processesStalled) // Then nothing is said about names, which come after them.
        m_processPage->setNotice(tr("The list of processes can't be updated right now, because one of them doesn't answer."), {});
    else if (m_appInfo.state == AppInfo::Stalled)
        m_processPage->setNotice(tr("App names can't be shown right now."), {});
    else if (m_appInfo.state == AppInfo::Missing)
        m_processPage->setNotice(tr("App names can't be shown. This file can't be read: %1").arg(shortPath(m_appInfo.file)),
                                 m_appsNotice->toolTip());
    else
        m_processPage->setNotice(m_appsNotice->text(), m_appsNotice->toolTip());
}

void AboutWindow::showNoVerifiedTargets(const QString &title, const QString &name, const EndTargets &targets)
{
    auto text = tr("No running processes for %1 could be verified in this session.").arg(name);
    const auto skipped = endTargetSkips(targets);
    if (skipped.total())
        text += u'\n' + tr("%1 skipped for identity, %2 for session.").arg(skipped.identity).arg(skipped.session);
    openMessage(this, QMessageBox::Information, title, text);
}

void AboutWindow::endSelectedApplication()
{
    if (const auto *app = selectedApplication())
        endApplication(app->id);
}

void AboutWindow::endApplication(const QString &id)
{
    if (m_endingTask || !canControlApplication(id))
        return;
    const auto *app = m_model->appById(id);
    if (!app)
        return;
    // A pending Close may not know the protocol yet. Invalidate its
    // picker even if End Task finishes before preparePicker() runs.
    ++m_closeSerial;
    if (m_tasks && m_taskPlugin->kind(m_tasks) == WindowTasks::Foreign)
        cancelAllCloses();
    else
        cancelClose(id);
    const auto displays = currentGraphicalDisplays();
    const auto source = m_endTaskSource ? *m_endTaskSource : systemEndTaskSource(m_paths, m_appReader);
    m_endingTask = true;
    m_endGuard = std::make_shared<SignalGuard>(std::stop_token{});
    updateApplicationActions();
    m_endStep = m_applicationJobs.start(this, id, m_endGuard, [app = *app, displays, source, stop = m_endGuard->stop()] {
        return prepareEndTask(app, displays, source, stop);
    }, [this, name = app->name, id](std::optional<std::shared_ptr<const EndTargets>> prepared) {
        if (!prepared || !*prepared) {
            m_endingTask = false;
            updateApplicationActions();
            showStepLate(tr("End Task"), {});
            return;
        }
        const auto &targets = *prepared;
        const bool available = targetsAvailable(*targets);
        if (available && endTargetCount(*targets)) {
            confirmEndTask(name, targets, id);
            return;
        }
        if (available)
            showNoVerifiedTargets(tr("End Task"), name, *targets);
        else
            showAppsUnavailable(tr("End Task"));
        m_endingTask = false;
        updateApplicationActions();
    });
}

QString AboutWindow::gameWarning(const QString &id) const
{
    if (!steamClientId(id))
        return {};
    QString name;
    for (int i = 0; i < m_model->rowCount(); ++i) {
        const auto &app = m_model->appAt(i);
        if (!steamGame(app.id))
            continue;
        if (!name.isEmpty())
            return tr("\n\nRunning games won't be ended, but they may stop working without Steam. Save your progress first if you can.");
        name = app.name;
    }
    return name.isEmpty() ? QString()
        : tr("\n\n%1 won't be ended, but it may stop working without Steam. Save your progress first if you can.").arg(name);
}

void AboutWindow::confirmEndTask(const QString &name, std::shared_ptr<const EndTargets> targets, const QString &id)
{
    auto *confirm = new QMessageBox(QMessageBox::Warning, tr("End Task"), QString(),
                                    QMessageBox::Cancel, this);
    m_endQuestion = confirm;
    // KDE's native dialog loses the Cancel default and focuses End Task (#624).
    confirm->setOption(QMessageBox::Option::DontUseNativeDialog);
    confirm->setAttribute(Qt::WA_DeleteOnClose);
    confirm->setTextFormat(Qt::PlainText);
    confirm->setText(tr("End %1?\n\nAll verified instances will be forced to quit. Unsaved work may be lost.").arg(name) + gameWarning(id));
    auto *end = confirm->addButton(tr("End Task"), QMessageBox::DestructiveRole);
    confirm->setDefaultButton(QMessageBox::Cancel);
    connect(confirm, &QDialog::finished, this, [this, confirm, end, targets, id] {
        const bool refused = confirm->clickedButton() == end && !targetsAvailable(*targets);
        if (confirm->clickedButton() != end || refused) {
            m_endingTask = false;
            updateApplicationActions();
            if (refused)
                showAppsUnavailable(tr("End Task"));
            return;
        }
        m_endGuard = std::make_shared<SignalGuard>(std::stop_token{});
        m_endStep = m_applicationJobs.start(this, id, m_endGuard, [targets, guard = m_endGuard] { return endTask(*targets, guard.get()); },
                                            [this](const std::optional<EndResult> &ended) {
            m_endingTask = false;
            updateApplicationActions();
            if (m_page == Page::Applications)
                restartSampling(/*refreshPss=*/false);
            if (!ended) {
                showStepLate(tr("End Task"), m_endGuard->sent());
                return;
            }
            const auto &result = *ended;
            if (result.unavailable) {
                showAppsUnavailable(tr("End Task"), {result.ended, result.failed});
            } else if (result.failed || result.skipped.total()) {
                auto text = result.failed
                    ? tr("Termination requested for %1 processes. Could not end %2 processes.").arg(result.ended).arg(result.failed)
                    : tr("Termination requested for %1 processes.").arg(result.ended);
                if (result.skipped.total()) {
                    text += u'\n' + tr("%1 skipped for identity, %2 for session.")
                        .arg(result.skipped.identity).arg(result.skipped.session);
                }
                openMessage(this, QMessageBox::Warning, tr("End Task"), text);
            } else if (!result.ended) {
                openMessage(this, QMessageBox::Information, tr("End Task"),
                            tr("The verified processes have already exited."));
            }
        });
    });
    confirm->open();
}

AboutWindow::~AboutWindow()
{
    m_screenshotCapture.reset();
    // First the actions, so that none goes on because its question to a reader ends
    // without an answer. Neither they nor the readers are waited for.
    cancelAllCloses();
    if (m_endGuard)
        m_endGuard->cancel();
    if (m_processPage)
        m_processPage->cancelAction();
    m_pageStop.request_stop();
    m_appReader->close();
    if (m_processReader)
        m_processReader->close();
    // QWidget::~QWidget() clears focus while closing the window, after this
    // destructor finishes; disconnect before focusChanged can touch *this (#57).
    disconnect(m_overlayFocus);
    if (m_settingsMenu)
        m_settingsMenu->hide();
    if (m_applicationMenu)
        m_applicationMenu->hide();
    // Never waits, even for a disk that doesn't answer.
    m_diskScanner.reset();
    m_desktopStop.request_stop();
    m_stop.request_stop();
    // main() would soon cut it off, and a healthy but slow drive wouldn't get
    // the picture. The window is hidden by now.
    for (QDeadlineTimer limit(2s); m_screenshotSaving.isRunning() && !limit.hasExpired();)
        QThread::msleep(2);
    m_watcher.waitForFinished();
    // The event loop may already have stopped, so the per-process kill
    // timers cannot enforce a shared shutdown deadline here.
    QList<GpuHelper *> helpers;
    for (const auto &session : m_gpuSessions)
        if (session.helper)
            helpers.append(session.helper.get());
    if (helpers.size() > 1)
        GpuHelper::finishAll(helpers);
    // Destroy views before their stores, ahead of QWidget's child cleanup.
    delete m_gpuPage;
    delete m_networkPage;
    delete m_diskPage;
    if (m_privAction) {
        if (m_privAction->isRunning()) {
            connect(m_privAction, &PrivAction::finished, m_privAction, &QObject::deleteLater);
        } else {
            delete m_privAction;
        }
        m_privAction = nullptr;
    }
}

bool AboutWindow::event(QEvent *ev)
{
    const bool handled = QWidget::event(ev);
    if (!m_timer) {
        return handled;
    }
    switch (ev->type()) {
    case QEvent::Resize:
        fitRail();
        if (!m_overlay->isHidden()) {
            m_overlay->setGeometry(rect());
        }
        break;
    case QEvent::WindowDeactivate:
        closeOverlay();
        break;
    case QEvent::Hide:
        closeOverlay(false);
        if (m_settingsMenu)
            m_settingsMenu->hide();
        updateSampling();
        break;
    case QEvent::Show:
        // Normal first show precedes exposure. Let the first expose choose
        // the initial task instead of racing it with a hidden seed.
        if (!recording() && !isMinimized() && !visibleForSampling())
            break;
        [[fallthrough]];
    case QEvent::WindowStateChange:
        // Wait for a fresh expose after a Processes resume. During Show
        // and restore the platform handle may still carry the old expose.
        if (m_page != Page::Processes || isMinimized()) {
            updateSampling();
        } else {
            QTimer::singleShot(0, this, [this] {
                if (m_page == Page::Processes)
                    updateSampling();
            });
        }
        break;
    case QEvent::FontChange:
    case QEvent::ApplicationFontChange:
    case QEvent::DevicePixelRatioChange:
        scheduleLayout();
        m_model->setIconScale(devicePixelRatioF());
        break;
    case QEvent::StyleChange:
        scheduleLayout();
        m_rail->reloadIcons();
        m_model->scheduleIconReload();
        break;
    case QEvent::ThemeChange:
        m_rail->reloadIcons();
        m_model->scheduleIconReload();
        break;
    default:
        break;
    }
    return handled;
}

bool AboutWindow::eventFilter(QObject *watched, QEvent *ev)
{
    if (watched == m_overlay) {
        if (ev->type() == QEvent::MouseButtonPress) {
            closeOverlay();
            return true;
        }
        return false;
    }
    if (watched == windowHandle()) {
        // The window's own Resize is not needed: the labels report every width
        // change that matters, and listening here ran a second, redundant
        // layout pass on every resize step (height-only drags included).
        if (ev->type() == QEvent::Expose) {
            updateSampling();
        } else if (ev->type() == QEvent::DevicePixelRatioChange) {
            scheduleLayout();
        }
    } else if (watched == m_apps->viewport()) {
        if (ev->type() == QEvent::Resize) {
            fitColumns(true);
        }
    } else if (ev->type() == QEvent::Resize) {
        // Fit single-line elided labels directly on their Resize event, before
        // the queued paint, so un-eliding during a horizontal drag does not
        // trigger a second paint of the group box on a 0 ms timer.
        for (auto &entry : m_elidedLabels) {
            if (watched == entry.label) {
                fitElidedLabel(entry);
                return QWidget::eventFilter(watched, ev);
            }
        }
        scheduleLayout(false); // Banner uses dynamic font stretch; defer it.
    } else if (ev->type() == QEvent::DevicePixelRatioChange) {
        scheduleLayout();

    }
    return QWidget::eventFilter(watched, ev);
}

void AboutWindow::showEvent(QShowEvent *ev)
{
    if (m_quitAfterPrivAction) {
        m_quitAfterPrivAction = false;
        if (m_privAction)
            m_privAction->clearFinishingNotification();
    }
    m_openForSampling = true;
    QWidget::showEvent(ev);
    if (auto *handle = windowHandle()) {
        handle->installEventFilter(this);
    }
    scheduleLayout();
}

bool AboutWindow::visibleForSampling() const
{
    const auto *handle = windowHandle();
    return isVisible() && !isMinimized() && (!handle || handle->isExposed());
}

AboutWindow::PageInterval AboutWindow::pageInterval(Page page) const
{
    const auto choice = intervalChoice(page);
    return choice == PageInterval::Inherit ? m_defaultInterval : choice;
}

AboutWindow::PageInterval AboutWindow::intervalChoice(Page page) const
{
    switch (page) {
    case Page::Applications:
    case Page::Processes: return PageInterval::TwoSeconds;
    case Page::Gpu: return m_gpuInterval;
    case Page::Network: return m_networkInterval;
    case Page::Disk: return m_diskInterval;
    case Page::Cpu: return m_cpuInterval;
    case Page::Memory: return m_memoryInterval;
    }
    return PageInterval::TwoSeconds;
}

void AboutWindow::setPageInterval(Page page, PageInterval interval)
{
    if (intervalChoice(page) == interval)
        return;
    const auto previous = pageInterval(page);
    const bool paused = interval == PageInterval::Paused;
    switch (page) {
    case Page::Applications:
    case Page::Processes:
        return;
    case Page::Gpu:
        m_gpuInterval = interval;
        break;
    case Page::Cpu:
        m_cpuInterval = interval;
        break;
    case Page::Memory:
        m_memoryInterval = interval;
        m_memoryReopenPending |= paused;
        break;
    case Page::Disk:
        m_diskInterval = interval;
        m_diskPauseBreak |= paused;
        break;
    case Page::Network:
        m_networkInterval = interval;
        m_networkPauseBreak |= paused;
        break;
    }
    if (previous != pageInterval(page))
        intervalChanged(page);
}

void AboutWindow::intervalChanged(Page page)
{
    if (m_page == page || page == Page::Disk || page == Page::Gpu || page == Page::Network)
        updateSampling();
}

// Whether a graph still has something to record while no page is sampled.
bool AboutWindow::backgroundWanted(bool visible) const
{
    const auto device = [this](bool RecordGraphs::*graph, Page page) {
        return switchedOn(graph) && pageInterval(page) != PageInterval::Paused;
    };
    return switchedOn(&RecordGraphs::cpu) || switchedOn(&RecordGraphs::memory)
        || (visible && (m_page == Page::Cpu || m_page == Page::Memory))
        || device(&RecordGraphs::network, Page::Network)
        // Without a disk the timer would tick for nothing. Watching for one
        // goes on without it, see watchDisks().
        || (device(&RecordGraphs::disk, Page::Disk) && (!m_firstResult || !m_diskStore.inventory().disks.isEmpty()))
        // The first result brings the cards. One that is only unavailable or
        // asleep for now still counts.
        || (device(&RecordGraphs::gpu, Page::Gpu) && (!m_firstResult || m_gpuStore.canRecordAny()));
}

// The first result can show that no card records, an Intel card can lose its
// helper, and the last disk can go. Without any other graph the timer would tick for nothing.
void AboutWindow::stopIfNothingRecords()
{
    if (m_background && !backgroundWanted(m_visibleSampling))
        updateSampling();
}

void AboutWindow::updateSampling(bool pageChanged)
{
    const bool open = m_openForSampling && !m_quitAfterPrivAction;
    const bool visible = open && visibleForSampling();
    m_visibilityKnown |= open;
    const auto interval = pageInterval(m_page);
    std::optional<std::chrono::milliseconds> cadence;
    if (visible && interval != PageInterval::Paused)
        cadence = std::chrono::milliseconds(int(interval));
    const bool background = !cadence && (visible || (open && switchedOn(&RecordGraphs::hidden)))
        && backgroundWanted(visible);
    if (cadence && m_page == Page::Gpu)
        m_gpuPage->applyChoice();
    // Keep a frozen copy through hide/show, even when the ring was empty.
    // On resume restore the live ring before advancing the displayed end.
    if (visible || interval != PageInterval::Paused) {
        if (m_page == Page::Cpu)
            m_cpuPage->setHistoryFrozen(interval == PageInterval::Paused);
        if (m_page == Page::Memory)
            m_memoryPage->setHistoryFrozen(interval == PageInterval::Paused);
    }
    if (cadence == m_samplingCadence && background == m_background && !pageChanged
        && visible == m_visibleSampling) {
        // A switch or another page's interval can still change which graphs
        // record. The running timer and the shown page stay as they are.
        syncGraphs();
        return;
    }
    // The check after a stall ends with the page that wanted it.
    if (pageChanged || !cadence) {
        m_pageStop.request_stop();
        m_pageStop = std::stop_source();
    }
    const bool wasPageSampling = m_samplingCadence.has_value();
    const bool wasRecording = recording();
    const bool returning = !m_visibleSampling && visible && !pageChanged;
    // Hidden samples update only the stores. Show them on entry or restore
    // before waiting for the foreground seed, keeping a paused Memory view frozen.
    if (pageChanged || returning) {
        if (m_page == Page::Network) {
            if (interval != PageInterval::Paused) {
                if (m_networkPauseBreak || (m_networkSampleTime && cpuSuspendedSince(*m_networkSampleTime)))
                    m_networkStore.breakHistory();
                m_networkStore.expire(cpuHistoryTimeMs());
            }
            m_networkPage->showStore();
        } else if (m_page == Page::Disk) {
            if (interval != PageInterval::Paused) {
                if (m_diskPauseBreak || (m_diskSampleTime && cpuSuspendedSince(*m_diskSampleTime)))
                    m_diskStore.breakHistory();
                m_diskStore.expire(cpuHistoryTimeMs());
            }
            m_diskPage->showStore();
        } else if (m_page == Page::Memory && (pageChanged || cadence) && !m_memoryHistory.isEmpty()) {
            // After a pause the last point is old, also if the graph is on
            // again but has no new point yet. End at the present, or it would
            // jump when the seed arrives.
            const bool current = m_graphs.memory && !m_memoryResumeBreak;
            m_memoryPage->showHistoryThrough(current || !cadence ? m_memoryHistory.last().timeMs
                                                                : cpuHistoryTimeMs(), m_memoryHistoryTotal);
        } else if (m_page == Page::Gpu && m_firstResult) {
            if (cadence)
                m_gpuStore.resume(m_gpuStore.selected(), cpuHistoryTimeMs());
            m_gpuPage->showCards();
        }
    }
    if (m_background && cadence)
        m_resetPowerOnNextSample = true; // Background seeds never read energy.
    m_background = background;
    m_samplingCadence = cadence;
    m_visibleSampling = visible;
    syncGraphs();
    updateCountersWanted();
    if (wasPageSampling != cadence.has_value())
        updateApplicationActions();
    m_coreReadPending = false;
    if (!visible && background && wasRecording) {
        // Preserve the running timer, a queued seed and any graph work in
        // flight. Only the foreground follow-ups and counters stop here.
        m_processKeepPending = false;
        if (wasPageSampling && m_page == Page::Network)
            m_networkPage->detachHistory();
        if (wasPageSampling && m_page == Page::Disk)
            m_diskPage->detachHistory();
        if (wasPageSampling && m_page == Page::Gpu && !m_gpuStore.canRecord(m_gpuStore.selected()))
            leaveCard(m_gpuStore.selected());
        serveCounterStop();
        return;
    }
    m_gpuHistoryPending = m_networkHistoryPending = m_diskHistoryPending = false;
    if (!recording()) {
        m_timer->stop();
        m_regularSamplePending = false;
        m_processKeepPending = false;
        m_immediateSamplePending = interval != PageInterval::Paused;
        m_stop.request_stop();
        serveCounterStop();
        if (wasRecording) {
            if (m_gpuPage)
                m_gpuPage->stop();
            if (pageInterval(Page::Network) != PageInterval::Paused)
                m_networkStore.stop(cpuHistoryTimeMs());
            if (pageInterval(Page::Disk) != PageInterval::Paused)
                m_diskStore.stop(cpuHistoryTimeMs());
            m_resetPowerOnNextSample = true;
            m_resetUsageOnNextSample = true;
        }
        return;
    }

    if (!visible) {
        // First show already minimized or fully covered.
        if (m_page == Page::Network)
            m_networkPage->detachHistory();
        if (m_page == Page::Disk)
            m_diskPage->detachHistory();
    } else if (background) {
        if (m_page == Page::Gpu)
            m_gpuPage->stop();
    } else if (m_page == Page::Processes && (!wasPageSampling || pageChanged)) {
        m_processPage->clearCpu();
    } else if (m_page == Page::Cpu) {
        m_coreReadPending = m_hasCoreTemperatureSensors && m_cpuPage->showingLiveCores();
        if (!wasPageSampling && !pageChanged)
            updateCpuPage(nullptr, false);
        if (!wasPageSampling || pageChanged || cadence != std::chrono::milliseconds(m_timer->interval()))
            m_resetPowerOnNextSample = true;
    }
    const auto active = recordingCadence();
    if (m_timer->interval() != active.count())
        m_timer->setInterval(active);
    if (!wasRecording)
        m_timer->start();
    restartSampling();
}

void AboutWindow::updateDiskWatcher(bool active)
{
    m_diskNotifier.reset();
    m_diskWatcher.reset();
    if (!active) {
        if (m_diskScanner)
            m_diskScanner->stopScanning();
        return;
    }
    applyDiskLists();
    // Listens before the first scan, or a disk that comes in between is missed.
    auto watcher = m_makeDiskWatcher ? m_makeDiskWatcher() : std::make_unique<DiskWatcher>();
    if (watcher && watcher->open()) { // Otherwise its page still finds new disks.
        m_diskWatcher = std::move(watcher);
        m_diskNotifier = std::make_unique<QSocketNotifier>(m_diskWatcher->descriptor(), QSocketNotifier::Read);
        connect(m_diskNotifier.get(), &QSocketNotifier::activated, this, [this] {
            if (m_diskWatcher->drain())
                scanDisks();
        });
    }
    if (!showsDisks())
        scanDisks(); // Its page scans on every visit anyway.
}

// What only its page shows, and only while it's shown.
void AboutWindow::updateDiskLooks(bool active)
{
    watchMounts(active);
    expireDiskDetails();
    if (!active) {
        if (m_diskScanner)
            m_diskScanner->stopLooking();
        return;
    }
    DiskMountWatch watch(::open(QFile::encodeName(m_paths.path(u"proc/self/mountinfo"_s)).constData(), O_RDONLY | O_CLOEXEC));
    const bool missed = m_mountWatch.changed();
    m_mountWatch = std::move(watch);
    if (missed) {
        // The sizes shown last may be another mount's by now. The next look
        // confirms them or brings new ones.
        ++m_mountChanges;
        if (m_diskScanner)
            m_diskScanner->mountsChanged(m_mountChanges);
        m_diskPage->withholdSpace();
    }
    scanDisks();
    lookAtDisks(true);
}

void AboutWindow::scanDisks()
{
    if (!watchDisks())
        return;
    m_diskLastScan = cpuHistoryTimeMs();
    if (!m_diskScanner) {
        m_diskLists = std::make_shared<DiskLists>();
        // Runs on the scan thread. That can outlive this window's scanner, but
        // then it doesn't call this any more.
        const auto publish = [this, lists = m_diskLists](const DiskInventory &inventory) {
            const std::scoped_lock lock(lists->mutex);
            if (lists->waiting.isEmpty())
                QMetaObject::invokeMethod(this, [this] { applyDiskLists(); }, Qt::QueuedConnection);
            lists->waiting.append(inventory);
        };
        m_diskScanner = m_makeDiskScanner ? m_makeDiskScanner(publish) : std::make_unique<DiskScanner>(publish, m_paths);
        if (m_diskScanner) {
            m_diskScanner->setFound([this, lists = m_diskLists](const DiskFindings &findings) {
                const std::scoped_lock lock(lists->mutex);
                if (!lists->found)
                    QMetaObject::invokeMethod(this, [this] { applyDiskFindings(); }, Qt::QueuedConnection);
                lists->found = findings;
            });
        }
    }
    if (m_diskScanner)
        m_diskScanner->scan();
}

void AboutWindow::applyDiskLists()
{
    // A paused page stays as it is. The lists wait for it, in order.
    if (!m_diskLists || pageInterval(Page::Disk) == PageInterval::Paused)
        return;
    QList<DiskInventory> lists;
    {
        const std::scoped_lock lock(m_diskLists->mutex);
        lists.swap(m_diskLists->waiting);
    }
    if (lists.isEmpty())
        return;
    const auto ids = [this] {
        QList<DiskId> result;
        for (const auto &disk : m_diskStore.inventory().disks)
            result << disk.id;
        return result;
    };
    const auto before = ids();
    const auto known = m_diskStore.inventory();
    const auto selection = [this] {
        const auto *selected = m_diskStore.selected();
        return selected ? std::optional(selected->id) : std::nullopt;
    };
    const auto chosen = selection();
    // The graphs may be looking at a disk that is gone now.
    const bool shown = m_page == Page::Disk && m_visibleSampling;
    if (shown)
        m_diskPage->detachHistory();
    for (const auto &list : std::as_const(lists))
        m_diskStore.setInventory(list);
    m_disksPending = true;
    if (shown)
        m_diskPage->showStore();
    // The first disk can start the timer and the last one stop it. Not from
    // here, because updateSampling() itself can have led here.
    if (known.disks.isEmpty() != m_diskStore.inventory().disks.isEmpty())
        QMetaObject::invokeMethod(this, [this] { updateSampling(); }, Qt::QueuedConnection);
    // A disk's type or state can decide what may be read from it. As long as
    // the same one is shown it stays the same visit, or its temperature would
    // be read again for every other disk that comes or goes.
    // What was found for the old list doesn't count any more either way.
    if (known != m_diskStore.inventory()) {
        ++m_diskListChanges;
        lookAtDisks(selection() != chosen);
    }
    // Read new disks now instead of a whole interval later. In the background
    // the next reading is soon enough.
    if (showsDisks() && ids() != before)
        restartSampling(false);
}

// Filesystems, space and the temperature, for what's on the page right now.
void AboutWindow::lookAtDisks(bool newVisit)
{
    if (!m_diskScanner || !showsDisks() || !m_diskStore.listed())
        return;
    if (newVisit || !m_diskVisit)
        ++m_diskVisit;
    m_diskLastLook = cpuHistoryTimeMs();
    DiskLook look;
    look.visit = m_diskVisit;
    look.mounts = m_mountChanges;
    look.list = m_diskListChanges;
    look.finished = m_diskStore.finished();
    look.inventory = m_diskStore.inventory();
    const auto *selected = m_diskStore.selected();
    look.temperature = selected;
    for (const auto &disk : look.inventory.disks) {
        if (!selected || disk.id == selected->id)
            look.shown << disk.id;
    }
    m_diskScanner->look(look);
}

void AboutWindow::applyDiskFindings()
{
    std::optional<DiskFindings> found;
    {
        const std::scoped_lock lock(m_diskLists->mutex);
        found.swap(m_diskLists->found);
    }
    // Another disk, another page, a pause or a change of mounts since then:
    // not for this view.
    if (found && found->visit == m_diskVisit && found->mounts == m_mountChanges && found->list == m_diskListChanges
        && showsDisks())
        m_diskPage->setDetails(found->details);
    expireDiskDetails();
}

// Readings expire values as well. This is for when none arrives: a disk or the
// worker can keep them waiting for as long as it likes.
void AboutWindow::expireDiskDetails()
{
    if (!m_diskDetailsTimer) {
        m_diskDetailsTimer = new QTimer(this);
        m_diskDetailsTimer->setSingleShot(true);
        m_diskDetailsTimer->setTimerType(Qt::PreciseTimer);
        connect(m_diskDetailsTimer, &QTimer::timeout, this, &AboutWindow::expireDiskDetails);
    }
    m_diskDetailsTimer->stop();
    if (!showsDisks())
        return; // Paused keeps what it shows.
    const auto now = cpuHistoryTimeMs();
    if (const auto next = m_diskPage->expireDetails(now))
        m_diskDetailsTimer->start(int(std::clamp<qint64>(*next - now, 1, DiskStore::DetailsLifetimeMs)));
}

void AboutWindow::watchMounts(bool active)
{
    m_mountNotifier.reset();
    m_mounts.reset();
    if (m_mountTimer)
        m_mountTimer->stop();
    if (!active)
        return;
    auto file = std::make_unique<QFile>(m_paths.path(u"proc/self/mountinfo"_s));
    if (!file->open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return;
    m_mounts = std::move(file);
    if (!m_mountTimer) {
        // Containers mount and unmount in bursts.
        m_mountTimer = new QTimer(this);
        m_mountTimer->setSingleShot(true);
        m_mountTimer->setInterval(200);
        connect(m_mountTimer, &QTimer::timeout, this, [this] { lookAtDisks(); });
    }
    // The file is always readable. A change is an exception (mounts_poll).
    m_mountNotifier = std::make_unique<QSocketNotifier>(m_mounts->handle(), QSocketNotifier::Exception);
    connect(m_mountNotifier.get(), &QSocketNotifier::activated, this, [this] {
        // Right away, so nothing found for the old mounts gets through. The
        // new look can wait for the end of a burst.
        ++m_mountChanges;
        if (m_diskScanner)
            m_diskScanner->mountsChanged(m_mountChanges);
        if (!m_mountTimer->isActive())
            m_mountTimer->start();
    });
}

void AboutWindow::updateNetworkWatcher(bool visible)
{
    if (!visible) {
        m_networkNotifier.reset();
        m_networkWatcher.reset();
        return;
    }
    m_networkResyncPending = true;
    auto watcher = m_makeNetworkWatcher ? m_makeNetworkWatcher() : std::make_unique<NetworkWatcher>();
    if (!watcher || !watcher->open())
        return;
    m_networkWatcher = std::move(watcher);
    m_networkNotifier = std::make_unique<QSocketNotifier>(m_networkWatcher->descriptor(), QSocketNotifier::Read);
    connect(m_networkNotifier.get(), &QSocketNotifier::activated, this, [this] {
        if (m_networkWatcher->drain(m_networkStore.inventory()))
            m_networkResyncPending = true;
    });
}

void AboutWindow::updateClockPreferences()
{
    if (m_preferences && m_preferences->isVisible())
        m_preferences->setClockState(m_precise, m_counterAccess, m_counterStatus, m_saveFailed,
                                     m_clockPolicy, m_defaultInterval, m_saving, m_record);
}

void AboutWindow::applySettings(const UserSettings &settings)
{
    const bool clocksChanged = m_precise.value_or(false) != settings.precise;
    const auto previous = pageInterval(m_page);
    const bool loaded = m_precise.has_value();
    m_precise = settings.precise;
    m_defaultInterval = settings.interval;
    m_record = settings.record;
    if (m_settingsMenu)
        static_cast<SettingsMenu *>(m_settingsMenu)->syncDefault();
    // Every value is in place before a seed starts, even on late startup load.
    // A window that is about to appear still looks hidden, so its first event
    // chooses the first task.
    if (m_visibilityKnown)
        updateSampling();
    else
        syncGraphs();
    if (previous == pageInterval(m_page) && clocksChanged && m_page == Page::Cpu && m_samplingCadence) {
        updateCountersWanted();
        m_coreReadPending = m_hasCoreTemperatureSensors && m_cpuPage->showingLiveCores();
        restartSampling(false);
    }
    // If loading finished second, complete the first result's deferred work.
    if (!loaded && devicesReady() && recording() && !m_refreshActive) {
        if (m_samplingCadence && (m_page == Page::Disk || m_page == Page::Network || m_page == Page::Gpu))
            restartSampling(false);
        else {
            queueHistories();
            drainSamples();
        }
    }
    updateClockPreferences();
}

void AboutWindow::saveSettings()
{
    if (!m_precise)
        return;
    m_saving = true;
    updateClockPreferences();
    m_clockSettings->save(settings());
}

void AboutWindow::updateCountersWanted(bool reset)
{
    const bool wanted = m_precise.value_or(false) && m_page == Page::Cpu && m_samplingCadence;
    if (wanted == m_countersWanted && !reset)
        return;
    m_stopCountersPending |= m_countersWanted;
    m_privilegeReset |= reset && m_stopCountersPending;
    m_countersWanted = wanted;
    ++m_clockGeneration;
    m_counterAccess = CounterAccess::Untested;
    m_counterStatus = {};
    m_clockPolicy.referencePending = false;
    m_clockPolicy.observed = false;
    updateClockPreferences();
}

// A stop shares the collector gate but has no page, timer or cancellation
// dependency. A quick return leaves the replacement seed queued behind it.
bool AboutWindow::serveCounterStop()
{
    if (!m_stopCountersPending)
        return false;
    if (!m_refreshActive) {
        m_stopCountersPending = false;
        SampleTask task;
        task.kind = SampleKind::StopCounters;
        task.resetPower = std::exchange(m_privilegeReset, false);
        dispatchSample(task);
    }
    return true;
}

void AboutWindow::privilegesChanged()
{
    updateCountersWanted(true);
    m_resetPowerOnNextSample = true;
    if (m_page == Page::Cpu && m_samplingCadence) {
        m_coreReadPending = m_hasCoreTemperatureSensors && m_cpuPage->showingLiveCores();
        restartSampling(/*refreshPss=*/false);
    } else {
        serveCounterStop();
    }
}

void AboutWindow::restartSampling(bool refreshPss)
{
    m_immediateSamplePending = recording();
    m_regularSamplePending = false;
    m_gpuHistoryPending = m_networkHistoryPending = m_diskHistoryPending = false;
    m_refreshPssOnNextSample |= refreshPss;
    m_stop.request_stop();
    if (m_immediateSamplePending) {
        if (m_refreshActive)
            m_timer->start();
        refresh();
    }
}

void AboutWindow::fitColumns(bool viewportResized)
{
    auto *header = m_apps->header();
    const int rest = m_apps->viewport()->width()
        - header->sectionSize(Cpu) - header->sectionSize(Memory) - header->sectionSize(Share);
    const int width = std::max(header->minimumSectionSize(), rest);
    if (header->sectionSize(Application) == width) {
        return;
    }
    // On a viewport resize this runs before the paint that resize queued, and
    // that paint covers the whole viewport. QTreeView would otherwise answer
    // sectionResized with a second, 0 ms-timer repaint of the same rows. The
    // view recomputes its scroll ranges in its own resizeEvent, which runs
    // after this. Other callers (font changes) keep the normal signal.
    const QSignalBlocker blocker(viewportResized ? header : nullptr);
    header->resizeSection(Application, width);
}

void AboutWindow::scheduleLayout(bool metrics)
{
    m_metricsDirty = m_metricsDirty || metrics;
    if (!m_layoutPending) {
        m_layoutPending = true;
        QTimer::singleShot(0, this, &AboutWindow::updateLayout);
    }
}

void AboutWindow::updateLayout()
{
    m_layoutPending = false;
    // New sample text can raise the layout's minimum (cached by QLayout, so
    // this check is cheap); the window minimum must follow it.
    if (m_metricsDirty || layout()->minimumSize().width() > minimumWidth()) {
        m_metricsDirty = false;
        updateMetrics();
    }
    // A Wayland configure for the pre-sample estimate can arrive after
    // setMinimumWidth(). Repair it in the already queued layout pass.
    if (width() < minimumWidth()) {
        resize(minimumWidth(), height());
    }
    fitText();
}

void AboutWindow::registerElidedLabel(QLabel *label, const QString &initialText)
{
    label->installEventFilter(this);
    m_elidedLabels.append({label, initialText, -1, -1, 0, !initialText.isEmpty()});
}

void AboutWindow::setElidedText(QLabel *label, const QString &text)
{
    for (auto &entry : m_elidedLabels) {
        if (entry.label == label) {
            if (entry.fullText != text) {
                entry.fullText = text;
                entry.fullWidth = -1;
                entry.dirty = true;
            }
            return;
        }
    }
}

int AboutWindow::targetHeightForFourRows() const
{
    const auto margins = layout()->contentsMargins();
    int rowHeight = std::max(m_apps->fontMetrics().height() + 10, IconSize + 10);
    if (m_model->rowCount() > 0) {
        const int actual = m_apps->visualRect(m_model->index(0, 0)).height();
        if (actual > 0) {
            rowHeight = std::max(rowHeight, actual);
        }
    }
    const int headerHeight = std::max(m_apps->header()->sizeHint().height(),
                                      m_apps->header()->fontMetrics().height() + 12);
    const int tableHeight = headerHeight + m_apps->frameWidth() * 2 + 4 * rowHeight + 8;
    const int spacing = m_pageLayout->spacing() * 3;
    const int bannerHeight = std::max(48, m_banner->sizeHint().height() + m_system->sizeHint().height() + 2);
    const int groupHeight = m_systemInfo->sizeHint().height();
    const int gripHeight = m_sizeGrip->sizeHint().height();
    int target = std::max(330, margins.top() + margins.bottom() + spacing + bannerHeight + groupHeight + tableHeight + gripHeight);
    if (isVisible() && m_apps->viewport()->height() > 0) {
        const int wantViewport = 4 * rowHeight + 4;
        if (m_apps->viewport()->height() < wantViewport) {
            target = std::max(target, height() + (wantViewport - m_apps->viewport()->height()));
        }
    }
    return target;
}

void AboutWindow::updateMetrics()
{
    ++m_fontGeneration;
    QFont bold = font();
    bold.setBold(true);
    for (auto *label : m_boldLabels) {
        if (label->font() != bold) {
            label->setFont(bold);
        }
    }
    const QFont small = secondaryFont(font());
    for (auto *label : {m_cpuCounts, m_cpuFavored}) {
        if (label->font() != small) {
            label->setFont(small);
        }
    }
    const auto typicalZram = tr("%1 compressed (zram)").arg(readableSize(999ULL * 1024 * 1024));
    m_fields->setColumnMinimumWidth(2, QFontMetrics(bold).horizontalAdvance(typicalZram) + 2);
    auto *header = m_apps->header();
    const QFontMetrics metrics(header->font());
    const auto cpuHeading = m_model->headerData(Cpu, Qt::Horizontal, Qt::DisplayRole).toString();
    // Sortable columns also need room for the style's sort arrow (#43): Qt's
    // own section size hint includes it, so never go below that.
    header->resizeSection(Cpu, std::max({metrics.horizontalAdvance(cpuHeading) + 24,
                                         metrics.horizontalAdvance(formatCpuPercent(100.0)) + 24,
                                         metrics.horizontalAdvance(ApplicationMemoryModel::cpuPlaceholder()) + 24,
                                         header->sectionSizeHint(Cpu)}));
    const auto memoryHeading = m_model->headerData(Memory, Qt::Horizontal, Qt::DisplayRole).toString();
    header->resizeSection(Memory, std::max({metrics.horizontalAdvance(memoryHeading) + 24,
                                            metrics.horizontalAdvance(ApplicationMemoryModel::unavailableText()) + 24,
                                            // The longest one, 1023.9 MB.
                                            metrics.horizontalAdvance(ApplicationMemoryModel::approximateText(1048473)) + 24,
                                            header->sectionSizeHint(Memory)}));
    using Metric = ApplicationMemoryModel::ShareMetric;
    header->resizeSection(Share, std::max({164,
                                           metrics.horizontalAdvance(ApplicationMemoryModel::shareHeading(Metric::Ram)) + 24,
                                           metrics.horizontalAdvance(ApplicationMemoryModel::shareHeading(Metric::Cpu)) + 24}));
    fitColumns();
    m_rail->updateWidths();
    const auto margins = layout()->contentsMargins();
    // QStackedLayout caches its pages' minima across font and content changes.
    m_systemInfo->layout()->activate();
    m_systemInfo->updateGeometry();
    m_applicationsPage->layout()->invalidate();
    m_applicationsPage->updateGeometry();
    m_pages->layout()->invalidate();
    m_pages->updateGeometry();
    m_pageLayout->invalidate();
    const QFont cpuSmall = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
    const int cpuWidth = CpuPage::requiredWidth(font(), cpuSmall, m_cpuColumns);
    const int pageWidth = std::max({548, cpuWidth + margins.left() + margins.right(),
                                    m_pageLayout->minimumSize().width() + margins.left() + margins.right(),
                                    header->sectionSize(Cpu) + header->sectionSize(Memory) + header->sectionSize(Share)
                                        + metrics.horizontalAdvance(tr("Application")) * 2 + 40});
    // A floor, not a fixed width: the window can grow sideways and the
    // Application column takes the extra room. Qt widens the window itself
    // when the floor rises above the current width (e.g. a bigger font).
    const bool atOpeningSize = !m_openingSize.isEmpty() && size() == m_openingSize;
    m_foldThreshold = pageWidth + m_rail->expandedWidth;
    const int floor = pageWidth + m_rail->foldedWidth;
    if (minimumWidth() != floor) {
        setMinimumWidth(floor);
        if (atOpeningSize && (floor > m_openingSize.width() || m_correctOpeningWidth)) {
            if (width() != floor) {
                resize(floor, height());
            }
            m_openingSize.setWidth(floor);
        }
    }
    m_correctOpeningWidth = false;
    if (!m_openingSize.isEmpty()) {
        fitRail();
    }
    const qreal ratio = windowHandle() ? windowHandle()->devicePixelRatio() : devicePixelRatioF();
    if (m_penguin->pixmap().isNull() || !qFuzzyCompare(m_penguin->pixmap().devicePixelRatio(), ratio)) {
        m_penguin->setPixmap(windowIcon().pixmap(QSize(48, 48), ratio));
    }
    layout()->activate();
    if (atOpeningSize) {
        // The bigger minimum can grow the height too; still the opening size (#56).
        m_openingSize = m_openingSize.expandedTo(size());
    }
    m_bannerBaseWidth = -1;
    m_bannerDirty = true;
}

void AboutWindow::fitElidedLabel(ElidedLabel &entry)
{
    if (entry.fullText.isEmpty() || !entry.label->isVisibleTo(this)) {
        return;
    }
    const int width = entry.label->contentsRect().width();
    if (!entry.dirty && entry.lastWidth == width && entry.fontGen == m_fontGeneration) {
        return;
    }
    if (entry.fullWidth < 0 || entry.fontGen != m_fontGeneration) {
        entry.fullWidth = entry.label->fontMetrics().horizontalAdvance(entry.fullText);
    }
    const QString fitted = (width > 0 && entry.fullWidth <= width)
        ? entry.fullText
        : entry.label->fontMetrics().elidedText(entry.fullText, Qt::ElideRight, width);
    if (entry.label->text() != fitted) {
        entry.label->setText(fitted);
    }
    entry.lastWidth = width;
    entry.fontGen = m_fontGeneration;
    entry.dirty = false;
    ++m_counters.textRefits;
}

// Width-dependent only: runs on label resizes and changed text, skipping any
// label whose text, width and font metrics have not changed (#12).
void AboutWindow::fitText()
{
    if (m_machine) {
        const int available = m_banner->contentsRect().width();
        if (m_bannerDirty || m_bannerLastWidth != available || m_bannerFontGen != m_fontGeneration) {
            if (m_bannerBaseWidth < 0) {
                m_bannerBaseFont = font();
                m_bannerBaseFont.setFamily(u"serif"_s);
                m_bannerBaseFont.setStyleHint(QFont::Serif);
                m_bannerBaseFont.setPointSizeF(std::max(20.0, m_bannerBaseFont.pointSizeF() + 9));
                m_bannerBaseFont.setStretch(QFont::SemiCondensed);
                m_bannerBaseWidth = QFontMetrics(m_bannerBaseFont).horizontalAdvance(m_machine->bannerName);
            }
            QFont bannerFont = m_bannerBaseFont;
            if (m_bannerBaseWidth > available && available > 0) {
                bannerFont.setStretch(std::max(1, bannerFont.stretch() * available / m_bannerBaseWidth));
            }
            if (m_banner->font() != bannerFont) {
                m_banner->setFont(bannerFont);
            }
            const QString fitted = (m_bannerBaseWidth <= available && bannerFont == m_bannerBaseFont)
                ? m_machine->bannerName
                : m_banner->fontMetrics().elidedText(m_machine->bannerName, Qt::ElideRight, available);
            m_banner->setText(fitted);
            m_bannerLastWidth = available;
            m_bannerFontGen = m_fontGeneration;
            m_bannerDirty = false;
            ++m_counters.textRefits;
        }
    }
    for (auto &entry : m_elidedLabels) {
        fitElidedLabel(entry);
    }
}

void AboutWindow::populateHardware()
{
    const auto &machine = *m_machine;

    const QString cpuName = machine.cpuModel.isEmpty() ? tr("Unknown processor") : machine.cpuModel;
    const QString countsLine = formatProcessorCounts(machine);
    const QString cpuTooltip = formatProcessorTooltip(machine, countsLine);

    setElidedText(m_cpuValue, cpuName);
    m_cpuValue->setAccessibleName(tr("Processor: %1").arg(cpuName));
    m_cpuValue->setToolTip(cpuTooltip);

    if (!countsLine.isEmpty()) {
        setElidedText(m_cpuCounts, countsLine);
        m_cpuCounts->setAccessibleName(countsLine);
        m_cpuCounts->setToolTip(cpuTooltip);
        m_cpuCounts->setVisible(ShowProcessorCounts);
    } else {
        m_cpuCounts->hide();
    }

    if (machine.favoredCores) {
        const QString favoredLine = formatFavoredLine(*machine.favoredCores);
        setElidedText(m_cpuFavored, favoredLine);
        m_cpuFavored->setAccessibleName(favoredLine);
        m_cpuFavored->setToolTip(cpuTooltip);
        m_cpuFavored->setVisible(ShowProcessorCounts);
    } else {
        // No favored distinction: hide the second count line; the table takes
        // its space without shrinking the window (#8).
        m_cpuFavored->hide();
    }

    const auto &gpus = machine.gpus;
    if (gpus.isEmpty()) {
        m_gpuCaptions[0]->hide();
        m_gpuValues[0]->hide();
    } else {
        // Move the memory row down if more than two GPUs need extra rows of three.
        const int extraGpuRows = gpus.size() > 2 ? int((gpus.size() - 2 + 2) / 3) : 0;
        const int gapRow = 2 + extraGpuRows * 2;
        const int newMemoryRow = gapRow + 1;
        if (newMemoryRow != m_memoryRow) {
            m_fields->setRowMinimumHeight(m_memoryRow - 1, 0);
            m_fields->setRowMinimumHeight(gapRow, 4);
            QLabel *const memValues[3] = {m_total, m_available, m_swap};
            for (int col = 0; col < 3; ++col) {
                m_fields->removeWidget(m_memoryCaptions[col]);
                m_fields->removeWidget(memValues[col]);
                m_fields->addWidget(m_memoryCaptions[col], newMemoryRow, col);
                m_fields->addWidget(memValues[col], newMemoryRow + 1, col);
            }
            m_memoryRow = newMemoryRow;
        }

        QFont bold = font();
        bold.setBold(true);
        for (qsizetype i = 0; i < gpus.size(); ++i) {
            const QString caption = gpus.size() == 1 ? tr("GPU") : tr("GPU %1").arg(i + 1);
            if (i >= m_gpuValues.size()) {
                auto *capLabel = plainLabel(caption);
                auto *valLabel = plainLabel(gpus[i].name);
                valLabel->setFont(bold);
                valLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
                const int row = i == 1 ? 0 : 2 + int((i - 2) / 3) * 2;
                const int col = i == 1 ? 2 : int((i - 2) % 3);
                m_fields->addWidget(capLabel, row, col);
                m_fields->addWidget(valLabel, row + 1, col, Qt::AlignTop);
                m_gpuCaptions.append(capLabel);
                m_gpuValues.append(valLabel);
                m_boldLabels.append(valLabel);
                registerElidedLabel(valLabel);
            } else {
                m_gpuCaptions[i]->setText(caption);
            }
            m_gpuCaptions[i]->show();
            m_gpuValues[i]->show();
            setElidedText(m_gpuValues[i], gpus[i].name);
            m_gpuValues[i]->setAccessibleName(tr("%1: %2").arg(caption, gpus[i].name));
            m_gpuValues[i]->setToolTip(formatGpuTooltip(gpus[i]));
        }
    }

    m_fields->invalidate();
    m_fields->activate();
    m_systemInfo->updateGeometry();
    layout()->invalidate();
    layout()->activate();
}

void AboutWindow::refresh()
{
    if (serveCounterStop() || !recording())
        return;
    if (m_refreshActive) {
        // Keep the next nominal deadline when a sensor read delays this tick.
        if (!m_immediateSamplePending
            && (m_coreReadActive || m_gpuHistoryActive || m_networkHistoryActive || m_diskHistoryActive || (!m_background && m_page == Page::Gpu)))
            m_regularSamplePending = true;
        return;
    }

    const bool seed = std::exchange(m_immediateSamplePending, false);
    if (seed)
        m_timer->start(); // Start the interval when the replacement task can run.
    SampleTask task;
    task.page = m_page;
    task.cadence = recordingCadence();
    if (!m_visibleSampling && m_timer->interval() != task.cadence.count()) {
        // The first tick was armed at the old page interval. Its elapsed
        // time must be checked against that interval before switching to 2 s.
        if (!seed)
            task.cadence = std::chrono::milliseconds(m_timer->interval());
        m_timer->setInterval(MemoryCollector::SampleInterval);
    }
    task.kind = seed ? SampleKind::Seed : SampleKind::Regular;
    task.background = m_background;
    task.deferDevices = !devicesReady()
        && (m_page == Page::Disk || m_page == Page::Gpu || m_page == Page::Network);
    task.cpuGraph = recordCpu();
    task.memoryGraph = recordMemory();
    if (task.background && m_firstResult && !task.cpuGraph && !task.memoryGraph) {
        // Only Disk, Network or GPU is left, so there is no shared reading to
        // wait for. A usage reset must not stay behind and fire in a later seed,
        // it would add a second gap (#418). The pending break marks the gap.
        if (seed)
            m_resetUsageOnNextSample = false;
        queueHistories(&task);
        startHistories();
        return;
    }
    if (!task.background) {
        task.processEntry = task.page == Page::Processes && m_processEntryPending;
        task.reopenMemory = task.page == Page::Memory && m_memoryReopenPending;
        if (task.page == Page::Gpu) {
            task.gpuIndex = m_gpuStore.selected();
            task.gpuEntry = std::exchange(m_gpuPending, false) || seed;
        }
        if (task.page == Page::Network && !task.deferDevices) {
            task.resyncNetwork = std::exchange(m_networkResyncPending, false);
            task.networkIfindex = m_networkPage->selectedIfindex();
        }
        if (task.page == Page::Disk && !task.deferDevices && std::exchange(m_disksPending, false))
            task.disks = m_diskStore.inventory();
        if (task.page == Page::Applications && m_refreshPssOnNextSample)
            task.pssMode = MemoryCollector::PssMode::Refresh;
    }
    if (seed) {
        task.resetUsage = m_resetUsageOnNextSample;
        task.resetPower = m_resetPowerOnNextSample;
    }
    m_counters.memoryReadRequests += !task.background && task.page == Page::Applications;
    dispatchSample(task, !task.background && task.page == Page::Cpu && !seed
                   && m_hasCoreTemperatureSensors && m_cpuPage->showingLiveCores());
}

void AboutWindow::leaveCard(int index)
{
    if (index < 0 || index >= int(m_gpuSessions.size()))
        return;
    auto &session = m_gpuSessions[index];
    ++session.visit;
    if (!recordOtherGpus() || !m_gpuStore.canRecord(index) || session.unavailable) {
        if (session.helper)
            session.helper->stop();
        session.lastStart.reset();
        m_gpuStore.stop(index);
    }
}

void AboutWindow::chooseIntel(int index, IntelSource source, bool failed)
{
    const bool selected = m_page == Page::Gpu && m_gpuStore.selected() == index;
    if ((!selected && !failed) || !m_gpuStore.intelCard(index))
        return;
    const auto choice = m_gpuStore.choice(index);
    if (choice.source == source || (source == IntelSource::Whole && choice.missing))
        return;
    m_gpuStore.choose(index, source, failed);
    if (selected && m_settingsMenu && m_settingsMenu->isVisible())
        static_cast<SettingsMenu *>(m_settingsMenu)->syncIntel();
    if (!recordGpu())
        return;
    auto &session = m_gpuSessions[index];
    if (session.helper)
        session.helper->stop();
    session.lastStart.reset();
    ++session.visit;
    if (!selected || !m_samplingCadence) {
        m_gpuStore.applyChoice(index);
        stopIfNothingRecords();
        return;
    }
    m_gpuPage->applyChoice();
    m_gpuPending = true;
    refreshGpu();
}

// A card change leaves the regular deadline and both shared clocks alone.
void AboutWindow::refreshGpu()
{
    if (!devicesReady() || m_page != Page::Gpu || !m_samplingCadence || m_refreshActive || !m_gpuPending)
        return;
    SampleTask task;
    task.page = Page::Gpu;
    task.kind = SampleKind::GpuOnly;
    task.cadence = *m_samplingCadence;
    task.gpuIndex = m_gpuPage->selected();
    task.gpuEntry = true;
    m_gpuPending = false;
    dispatchSample(task, false);
}

void AboutWindow::refreshProcessesAfterAction()
{
    if (m_page != Page::Processes || !m_samplingCadence || m_processEntryPending)
        return;
    m_processKeepPending = m_refreshActive;
    if (m_refreshActive)
        return;
    SampleTask task;
    task.page = Page::Processes;
    task.kind = SampleKind::ProcessKeep;
    task.cadence = *m_samplingCadence;
    dispatchSample(task, false);
}

void AboutWindow::dispatchSample(SampleTask task, bool readCores)
{
    m_refreshActive = true;
    m_stoppedInTask = {};
    if (task.page == Page::Processes && !task.background && !m_processReader) {
        ProcessPaths paths;
        paths.root = QFile::encodeName(m_paths.path(u"proc"_s));
        paths.uid = m_paths.uid;
        paths.appSlice = m_paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice"_s.arg(paths.uid));
        m_processNames = std::make_unique<ProcessNames>(paths);
        m_processReader = std::make_unique<ProcessReader>(std::move(paths));
    }
    m_stop = std::stop_source();
    if (task.kind != SampleKind::StopCounters)
        task.stop = m_stop.get_token();
    task.pageStop = m_pageStop.get_token();
    task.precise = m_countersWanted && task.page == Page::Cpu && !task.background;
    task.clockGeneration = m_clockGeneration;
    if (task.precise)
        task.clockPolicy = m_clockPolicy;
    const bool regular = task.kind == SampleKind::Regular;
    if (!task.background && !task.deferDevices && task.page == Page::Gpu && task.gpuIndex >= 0
        && task.kind != SampleKind::GpuHistory) {
        auto &session = m_gpuSessions[task.gpuIndex];
        task.started = std::chrono::duration_cast<std::chrono::milliseconds>(m_cpuCollector->now().boottime).count();
        task.due = session.needsPoint
            || due(task.started, session.lastStart, int(pageInterval(Page::Gpu)), regular, task.cadence.count());
        task.gpuVisit = session.visit;
        task.intel.source = m_gpuStore.choice(task.gpuIndex).source;
        task.intel.keepBaseline = !task.due;
        if (session.helper)
            task.intel.totals = session.helper->totals();
    }
    if (!task.background && !task.deferDevices && task.page == Page::Network && task.kind != SampleKind::NetworkHistory) {
        task.started = std::chrono::duration_cast<std::chrono::milliseconds>(m_cpuCollector->now().boottime).count();
        task.due = due(task.started, m_networkLastStart, int(pageInterval(Page::Network)), regular, task.cadence.count());
    }
    if (!task.background && !task.deferDevices && task.page == Page::Disk && task.kind != SampleKind::DiskHistory) {
        task.started = std::chrono::duration_cast<std::chrono::milliseconds>(m_cpuCollector->now().boottime).count();
        task.due = due(task.started, m_diskLastStart, int(pageInterval(Page::Disk)), regular, task.cadence.count());
    }
    if (task.diskCadence || (!task.background && !task.deferDevices && task.page == Page::Disk)) {
        m_diskStop = std::stop_source();
        task.diskStop = m_diskStop.get_token();
    }
    const bool needMachine = !m_machine.has_value();
    const QString prettyName = task.page == Page::Applications && m_machine ? m_machine->prettyName : QString();
    m_watcher.setFuture(QtConcurrent::run([this, task, readCores, needMachine, prettyName] {
        return collect(task, needMachine, readCores, prettyName);
    }));
}

// The names come after the rows, and only get what is left of the time. A list
// of apps that is slow or stuck never costs the rows (#756).
void AboutWindow::addProcessNames(Refresh &result, ProcessReader::Sample sample, Limits::Wait wait, bool again)
{
    result.processes = std::move(sample.rows);
    wait.until = std::min(wait.until, Limits::now() + Limits::values.names);
    const auto version = [](const AppReader::Version &version) { return ProcessNames::Version{version.list, version.number}; };
    m_processNames->apply(*result.processes, sample.changes, {
        [&]() -> std::optional<ProcessNames::Version> {
            auto answer = m_appReader->version(wait);
            result.appInfo = std::move(answer.info);
            return answer.value ? std::optional(version(*answer.value)) : std::nullopt;
        },
        [&] { return m_appReader->sessionDirectory(wait); },
        [&] {
            auto processes = m_processReader->ownerCapture(wait);
            if (!processes) // The rows have no names then, so the page has to say so (#773).
                result.appInfo = {AppInfo::Stalled, {}};
            return processes;
        },
        [&](OwnerCapture processes) -> std::optional<ProcessNames::Owners> {
            auto answer = m_appReader->owners(wait, std::move(processes));
            result.appInfo = std::move(answer.info);
            if (!answer.value)
                return std::nullopt;
            return ProcessNames::Owners{std::move(answer.value->apps), std::move(answer.value->names), version(answer.value->version)};
        },
    }, again);
}

AboutWindow::Refresh AboutWindow::collect(SampleTask task, bool needMachine, bool readCores, const QString &prettyName)
{
    Refresh result{};
    result.task = task;
    if (task.kind == SampleKind::StopCounters) {
        if (m_cpuCollector) {
            if (task.resetPower)
                m_cpuCollector->privilegesChanged();
            else
                m_cpuCollector->stopCounters();
        }
        return result;
    }
    const auto &stop = task.stop;
    const Limits::Wait wait{Limits::now() + Limits::values.whole, stop, task.pageStop};
    // The disks answer from memory, a network driver may not. So they come first
    // with a time of their own, and each can be stopped without the other.
    if (task.diskCadence && !task.diskStop.stop_requested()) {
        result.diskTime = m_cpuCollector->now();
        captureDisks(task);
    }
    if (task.kind == SampleKind::DiskHistory || stop.stop_requested())
        return result;
    if (task.kind == SampleKind::CoreTemperatures) {
        if (const auto *cpu = m_cpuCollector->sample(CpuSamplePart::CoreTemperatures, stop, task.cadence))
            result.cpu = *cpu;
        return result;
    }
    if (task.kind == SampleKind::NetworkHistory) {
        result.sampleTime = m_cpuCollector->now();
        captureNetworkCounters(task);
        return result;
    }
    if (task.kind == SampleKind::GpuHistory) {
        result.sampleTime = m_cpuCollector->now();
        if (!m_gpuCollector)
            m_gpuCollector = std::make_unique<GpuCollector>(m_paths, m_machine->gpus, CpuCollector::Clock{}, m_gpuFiles);
        for (auto &reading : m_gpuBatch) {
            if (stop.stop_requested())
                break;
            if (const auto *s = m_gpuCollector->sample(reading.index, false, stop, reading.request, true))
                reading.result = *s;
        }
        return result;
    }
    if (needMachine) {
        result.machine = readMachineInfo(m_paths, stop);
        if (stop.stop_requested())
            return result;
        m_cpuCollector = std::make_unique<CpuCollector>(m_paths, *result.machine);
    }
    if (task.resetPower)
        m_cpuCollector->resetPowerBaseline();
    if (task.resetUsage)
        m_cpuCollector->resetUsageBaseline();
    bool seed = task.kind == SampleKind::Seed;
    const auto part = seed ? CpuSamplePart::UsageBaseline : CpuSamplePart::Usage;
    const CpuSnapshot *cpu = nullptr;
    MeminfoSummary meminfo;
    // Applications, Processes and CPU always need /proc/stat. Elsewhere only
    // the CPU graph does, and without it the tick supplies the time.
    std::optional<CpuSampleTime> tick;
    const auto captureUsage = [&] {
        if (task.cpuGraph)
            m_cpuCollector->captureStat(stop);
        else
            tick = m_cpuCollector->now();
        return !stop.stop_requested();
    };
    const auto finishUsage = [&] {
        if (!tick)
            cpu = m_cpuCollector->finishCapturedUsage(stop, part, task.cadence);
    };
    const auto readMeminfo = [&] {
        if (task.memoryGraph)
            meminfo = m_memoryReaders->readMeminfo();
    };
    if (task.background || task.deferDevices) {
        if (!captureUsage())
            return result;
        readMeminfo();
        finishUsage();
    } else if (task.page == Page::Applications) {
        const QString &systemName = result.machine ? result.machine->prettyName : prettyName;
        auto apps = m_appReader->read(wait, systemName, task.pssMode, [this](std::stop_token token) {
            return m_cpuCollector->captureStat(token);
        });
        if (stop.stop_requested())
            return result;
        result.appInfo = std::move(apps.info);
        if (apps.value) {
            result.memory = std::move(apps.value);
        } else {
            // Nothing else on the page depends on the apps (#713, #718). A reading of
            // the CPU from before the wait is replaced.
            result.memory = m_memoryReaders->readApplications();
            result.memory->appsKnown = false;
            m_cpuCollector->captureStat(stop);
        }
        cpu = m_cpuCollector->finishCapturedUsage(stop, part, task.cadence);
        result.preserveAppCpu = seed && task.pssMode == MemoryCollector::PssMode::Scheduled;
        meminfo = {result.memory->total, result.memory->free, result.memory->available};
    } else if (task.page == Page::Processes) {
        using Sweep = ProcessCollector::Sweep;
        using CpuUpdate = ProcessCollector::CpuUpdate;
        if (task.kind == SampleKind::ProcessKeep) {
            auto answer = m_processReader->sample(wait, {}, Sweep::Cached, CpuUpdate::Keep);
            if (answer.sample)
                addProcessNames(result, std::move(*answer.sample), wait, false);
            result.processesStalled = answer.stalled && !stop.stop_requested();
            if (result.processesStalled) {
                m_processStuck = true;
                m_processSweep = Sweep::Full;
            }
            return result;
        }
        const auto stat = m_cpuCollector->captureStat(stop);
        if (stop.stop_requested())
            return result;
        const auto captured = m_processReader->captureCpu(stat);
        readMeminfo();
        const bool fresh = seed || m_processSweep == Sweep::Full || (m_processSampleTime && cpuSuspendedSince(*m_processSampleTime));
        // While a process doesn't answer only the processes begin anew. The graph
        // goes on with every update.
        if (!m_processStuck)
            seed = fresh;
        const auto sweep = fresh ? Sweep::Full : m_processSweep;
        auto answer = m_processReader->sample(wait, captured, sweep, fresh ? CpuUpdate::Seed : CpuUpdate::Regular);
        if (answer.sample)
            addProcessNames(result, std::move(*answer.sample), wait, task.processEntry);
        if (!result.processes || stop.stop_requested())
            m_processSweep = Sweep::Full;
        if ((!result.processes && !answer.stalled) || stop.stop_requested())
            return result;
        // A process that doesn't answer keeps the rows, not the graphs. Their
        // readings are made again, because these are from before the wait.
        result.processesStalled = m_processStuck = answer.stalled;
        if (answer.stalled) {
            m_cpuCollector->captureStat(stop);
            readMeminfo();
        }
        cpu = m_cpuCollector->finishCapturedUsage(stop, seed ? CpuSamplePart::UsageBaseline : part, task.cadence);
        if (cpu && result.processes) {
            m_processSampleTime = cpu->sampleTime;
            m_processSweep = sweep == Sweep::Even ? Sweep::Odd : Sweep::Even;
        }
    } else if (task.page == Page::Memory) {
        // Capture at the tick. Commit the baseline only after the Memory read,
        // which may block in a DIMM transfer or be cancelled on a page switch.
        if (!captureUsage())
            return result;
        if (!m_memoryCollector)
            m_memoryCollector = std::make_unique<MemoryPageCollector>(*m_memoryReaders);
        if (task.reopenMemory)
            m_memoryCollector->reopen();
        if (const auto *memory = m_memoryCollector->sample(stop)) {
            result.memoryPage = *memory;
            meminfo = memory->meminfo.summary;
        }
        finishUsage();
    } else if (task.page == Page::Gpu) {
        const bool only = task.kind == SampleKind::GpuOnly;
        if (!only && !captureUsage())
            return result;
        if (!m_gpuCollector) {
            const auto &cards = result.machine ? result.machine->gpus : m_machine->gpus;
            m_gpuCollector = std::make_unique<GpuCollector>(m_paths, cards, CpuCollector::Clock{}, m_gpuFiles);
        }
        if (const auto *snapshot = m_gpuCollector->sample(task.gpuIndex, task.gpuEntry, stop, task.intel))
            result.gpu = *snapshot;
        if (only || stop.stop_requested())
            return result;
        readMeminfo();
        finishUsage();
    } else if (task.page == Page::Disk) {
        if (!captureUsage())
            return result;
        // Hiding leaves this task to the other graphs.
        if (!task.diskStop.stop_requested()) {
            result.diskTime = m_cpuCollector->now();
            captureDisks(task);
        }
        if (stop.stop_requested())
            return result;
        readMeminfo();
        finishUsage();
    } else if (task.page == Page::Network) {
        if (!captureUsage())
            return result;
        captureNetworkCounters(task);
        if (stop.stop_requested())
            return result;
        readMeminfo();
        captureNetworkWifi(task);
        finishUsage();
    } else {
        if (task.precise)
            m_cpuCollector->startCounters(task.clockGeneration, task.clockPolicy);
        auto parts = part | CpuSamplePart::Clocks | CpuSamplePart::PackageTemperatures
            | CpuSamplePart::Power | CpuSamplePart::Load;
        if (readCores)
            parts |= CpuSamplePart::CoreTemperatures;
        cpu = m_cpuCollector->sample(parts, stop, task.cadence);
        if (cpu) {
            result.cpu = *cpu;
            if (!seed)
                readMeminfo();
        }
    }
    if (cpu)
        result.sampleTime = cpu->sampleTime;
    else if (tick && !stop.stop_requested())
        result.sampleTime = tick;
    else
        return result;
    result.seeded = seed;
    if (task.memoryGraph) {
        const auto available = meminfo.usableAvailable();
        result.memoryGraph = MemoryHistoryReading{*result.sampleTime, meminfo.total,
            available ? std::optional(*meminfo.total - *available) : std::nullopt};
    }
    if (cpu) {
        result.usageRead = true;
        result.pCapacity = cpu->pCapacity;
        result.usageInterrupted = cpu->usageInterrupted;
        if (!seed && task.cpuGraph) {
            result.graphPoint = CpuPoint{cpu->timeMs, cpu->pPercent ? cpu->pPercent : cpu->totalPercent,
                                         cpu->ePercent, cpu->breakBefore, int(task.cadence.count())};
            if (result.graphPoint->p)
                result.usageSample = cpu->sampleTime;
        }
    }
    return result;
}

void AboutWindow::captureDisks(const SampleTask &task)
{
    if (!m_diskCapture)
        m_diskCapture = std::make_unique<DiskCapture>(m_paths);
    if (task.disks)
        m_diskCapture->collector.setDisks(*task.disks);
    m_diskCapture->outdated = m_diskCapture->collector.readCounters(m_diskCapture->readings);
}

void AboutWindow::applyDisks(const SampleTask &task, const CpuSampleTime &time, bool foreground)
{
    constexpr qint64 ScanMs = 10000;
    const auto &capture = *m_diskCapture;
    const auto cadence = task.diskCadence.value_or(task.cadence);
    const auto end = std::chrono::duration_cast<std::chrono::milliseconds>(time.boottime).count();
    if (std::exchange(m_diskPauseBreak, false))
        m_diskStore.stop(end);
    const bool suspended = m_diskSampleTime && sampleCrossedSuspend(*m_diskSampleTime, time);
    m_diskSampleTime = time;
    if (task.due || suspended)
        m_diskLastStart = task.started;
    if (foreground)
        m_diskPage->applySample(capture.readings, cadence, !task.due, suspended, end);
    else
        m_diskStore.applySample(capture.readings, cadence, !task.due, suspended, end);
    // On its page also to check that the kernel still counts, which it
    // announces to nobody. In the background the next visit finds out.
    if (capture.outdated || suspended || (foreground && end - m_diskLastScan >= ScanMs))
        scanDisks();
    if (foreground && (suspended || end - m_diskLastLook >= ScanMs))
        lookAtDisks();
}

void AboutWindow::captureNetworkCounters(const SampleTask &task)
{
    if (!m_networkCapture) {
        m_networkCapture = std::make_unique<NetworkCapture>();
        m_networkCapture->collector = m_makeNetworkCollector ? m_makeNetworkCollector()
            : std::make_unique<NetworkCollector>(m_paths);
    }
    auto &capture = *m_networkCapture;
    if (!capture.collector)
        return;
    capture.inventoryFailed = false;
    if (task.resyncNetwork) {
        if (auto inventory = capture.collector->readInventory()) {
            ++capture.inventoryVersion;
            capture.inventory = std::move(*inventory);
            capture.counters.resize(size_t(capture.inventory.adapters.size()));
        } else {
            capture.inventoryFailed = true;
        }
    }
    const auto &adapters = std::as_const(capture.inventory.adapters);
    for (size_t i = 0; i < capture.counters.size() && !task.stop.stop_requested(); ++i) {
        const auto &adapter = adapters[qsizetype(i)];
        capture.counters[i] = adapter.connected && !adapter.adminDown && !adapter.runtimeSuspended
            ? capture.collector->readCounters(adapter.ifindex) : std::nullopt;
    }
}

void AboutWindow::captureNetworkWifi(const SampleTask &task)
{
    auto &capture = *m_networkCapture;
    capture.wifi.reset();
    capture.wifiIfindex = 0;
    if (!capture.collector || task.stop.stop_requested())
        return;
    const int selected = selectNetworkAdapter(capture.inventory, task.networkIfindex);
    const auto &adapters = std::as_const(capture.inventory.adapters);
    const auto adapter = std::ranges::find(adapters, selected, &NetworkAdapter::ifindex);
    if (adapter != adapters.end() && adapter->kind == NetworkKind::Wifi && adapter->connected
        && !adapter->adminDown && !adapter->runtimeSuspended) {
        capture.wifiIfindex = selected;
        capture.wifi = capture.collector->readWifi(selected);
    }
}

void AboutWindow::applyNetwork(const SampleTask &task, const CpuSampleTime &time, bool foreground)
{
    // The future has finished. The next worker can reuse these buffers after
    // the GUI accepts the capture, so steady samples need no result allocation
    // for the per-adapter readings.
    const auto &capture = *m_networkCapture;
    if (!capture.collector)
        return;
    const auto end = std::chrono::duration_cast<std::chrono::milliseconds>(time.boottime).count();
    if (std::exchange(m_networkPauseBreak, false))
        m_networkStore.stop(end);
    if (capture.inventoryVersion != m_networkInventoryVersion) {
        if (foreground)
            m_networkPage->setInventory(capture.inventory);
        else
            m_networkStore.setInventory(capture.inventory);
        m_networkInventoryVersion = capture.inventoryVersion;
    }
    m_networkResyncPending |= capture.inventoryFailed;
    const bool suspended = m_networkSampleTime && sampleCrossedSuspend(*m_networkSampleTime, time);
    m_networkSampleTime = time;
    if (task.due || suspended)
        m_networkLastStart = task.started;
    if (!foreground) {
        m_networkStore.applySample(capture.counters, task.cadence, !task.due, suspended, end);
        return;
    }
    m_networkPage->applySample(capture.counters, task.cadence, !task.due, suspended, end);
    if (capture.wifiIfindex)
        m_networkPage->applyWifi(capture.wifiIfindex, capture.wifi,
                                capture.wifi ? capture.wifi->networkName() : QStringView{});
}

void AboutWindow::changeCpuView(bool showCores)
{
    if (!showCores) {
        m_coreReadPending = false;
        if (m_coreReadActive)
            m_stop.request_stop();
        return;
    }
    if (m_page != Page::Cpu)
        return;
    const auto *machine = m_machine ? &*m_machine : nullptr;
    if (pageInterval(Page::Cpu) == PageInterval::Paused) {
        const auto temperatures = m_cpuReadingsHaveTemperatures
            ? std::span<const CpuReading>(m_cpuReadings) : std::span<const CpuReading>(m_coreTemperatures);
        m_cpuPage->setCoreReadings(machine, m_cpuReadings, m_cpuReadingsRegular, temperatures);
    } else if (m_samplingCadence) {
        m_cpuPage->setCoreReadings(machine, m_cpuReadings, m_cpuReadingsRegular, {});
        if (m_hasCoreTemperatureSensors) {
            m_coreReadPending = true;
            refreshCoreTemperatures();
        }
    }
}

void AboutWindow::refreshCoreTemperatures()
{
    if (!m_hasCoreTemperatureSensors || m_refreshActive || m_immediateSamplePending || !m_samplingCadence || !m_machine)
        return;
    m_coreReadPending = false;
    m_coreReadActive = true;
    SampleTask task;
    task.page = Page::Cpu;
    task.cadence = *m_samplingCadence;
    task.kind = SampleKind::CoreTemperatures;
    dispatchSample(task);
}

void AboutWindow::updateCoreTemperatureSensors(const CpuSnapshot &sample)
{
    if (!sample.temperatureSensorsKnown || m_hasCoreTemperatureSensors == sample.hasCoreTemperatureSensors)
        return;

    m_hasCoreTemperatureSensors = sample.hasCoreTemperatureSensors;
    if (!m_hasCoreTemperatureSensors) {
        m_cpuReadingsHaveTemperatures = false;
        for (auto &reading : m_cpuReadings) {
            reading.coreCelsius.reset();
            reading.coreTemperatureState = CpuTemperatureState::Normal;
            reading.coreTemperatureReason = CpuCoreTemperatureReason::NotSampled;
        }
        m_coreTemperatures.clear();
        m_coreReadPending = false;
        if (std::exchange(m_coreReadActive, false))
            m_stop.request_stop();
    } else {
        m_coreReadPending = m_samplingCadence.has_value() && m_cpuPage->showingLiveCores();
    }
}

void AboutWindow::updateCpuPage(CpuSnapshot *sample, bool regular)
{
    if (sample)
        updateCoreTemperatureSensors(*sample);
    const qint64 end = sample ? sample->timeMs : cpuHistoryTimeMs();
    std::optional<double> usage;
    if (m_currentUsageSample && (sample || !cpuSuspendedSince(*m_currentUsageSample))) {
        const auto &last = m_cpuHistory.last();
        if (last.p && last.timeMs > end - CpuHistory::SpanMs)
            usage = *last.p + last.e.value_or(0.);
    }
    const auto *machine = m_machine ? &*m_machine : nullptr;
    m_cpuPage->setMachine(machine);
    m_cpuPage->setSampleView(sample, usage, m_pCapacity, end, regular,
                            !regular && usage.has_value() && m_currentPointHasSpeed);
    const bool readTemperatures = m_hasCoreTemperatureSensors && regular
        && m_cpuPage->showingLiveCores() && !m_coreReadPending;
    if (m_cpuReadingsHaveTemperatures && !readTemperatures)
        m_coreTemperatures.swap(m_cpuReadings);
    if (sample)
        m_cpuReadings = std::move(sample->cpus);
    else
        m_cpuReadings.clear();
    m_cpuReadingsRegular = regular;
    m_cpuReadingsHaveTemperatures = false;
    if (m_cpuPage->showingLiveCores()) {
        const auto temperatures = readTemperatures
            ? std::span<const CpuReading>(m_cpuReadings) : std::span<const CpuReading>();
        m_cpuReadingsHaveTemperatures = !temperatures.empty();
        m_cpuPage->setCoreReadings(machine, m_cpuReadings, regular, temperatures);
    }
}

void AboutWindow::appendMemoryPoint(const MemoryHistoryReading &reading, std::chrono::milliseconds cadence)
{
    using std::chrono::duration_cast;
    using std::chrono::milliseconds;
    const auto &now = reading.time;
    const bool interrupted = m_memorySampleTime && (sampleCrossedSuspend(*m_memorySampleTime, now)
        || now.boottime - m_memorySampleTime->boottime > 3 * cadence / 2);
    m_memorySampleTime = now;
    m_memoryResumeBreak |= interrupted;
    const bool breakBefore = reading.inUse && std::exchange(m_memoryResumeBreak, false);
    m_memoryHistory.append({duration_cast<milliseconds>(now.boottime).count(), reading.inUse,
                            breakBefore, int(cadence.count())});
    m_memoryHistoryTotal = reading.total;
}

bool AboutWindow::recordDisk() const
{
    return recording() && devicesReady() && pageInterval(Page::Disk) != PageInterval::Paused
        && (switchedOn(&RecordGraphs::disk) || (m_samplingCadence && m_page == Page::Disk));
}

// Whether a disk would record if there was one. This needs no timer.
bool AboutWindow::watchDisks() const
{
    const bool background = m_openForSampling && !m_quitAfterPrivAction
        && (m_visibleSampling || switchedOn(&RecordGraphs::hidden));
    return devicesReady() && pageInterval(Page::Disk) != PageInterval::Paused
        && ((background && switchedOn(&RecordGraphs::disk)) || showsDisks());
}

bool AboutWindow::recordNetwork() const
{
    return recording() && devicesReady() && pageInterval(Page::Network) != PageInterval::Paused
        && (switchedOn(&RecordGraphs::network) || (m_samplingCadence && m_page == Page::Network));
}

bool AboutWindow::recordGpu() const
{
    return recording() && devicesReady() && pageInterval(Page::Gpu) != PageInterval::Paused
        && (switchedOn(&RecordGraphs::gpu) || (m_samplingCadence && m_page == Page::Gpu));
}

bool AboutWindow::backgroundGpu(int index) const
{
    return recordOtherGpus() && (m_page != Page::Gpu || !m_samplingCadence || index != m_gpuStore.selected())
        && m_gpuStore.canRecord(index);
}

AboutWindow::Graphs AboutWindow::graphs() const
{
    return {recordCpu(), recordMemory(), recordDisk(), recordNetwork(), recordGpu(), watchDisks(), showsDisks(), recordOtherGpus()};
}

void AboutWindow::syncGraphs()
{
    const auto next = graphs();
    // The next published point marks the gap. A reading under way drops the
    // point, also if the graph is on again by then.
    if (m_graphs.cpu && !next.cpu) {
        m_stoppedInTask.cpu = true;
        m_usageBreakPending = true;
        m_currentUsageSample.reset();
    }
    if (m_graphs.memory && !next.memory) {
        m_stoppedInTask.memory = true;
        m_memoryResumeBreak = true;
    }
    if (m_graphs.disk && !next.disk) {
        m_stoppedInTask.disk = true;
        m_diskStop.request_stop();
        m_diskHistoryPending = false;
        m_diskLastStart.reset();
        m_diskPauseBreak = true;
    }
    if (m_graphs.diskWatch != next.diskWatch)
        updateDiskWatcher(next.diskWatch);
    if (m_graphs.diskPage != next.diskPage)
        updateDiskLooks(next.diskPage);
    if (m_graphs.network != next.network) {
        updateNetworkWatcher(next.network);
        if (!next.network) {
            m_stoppedInTask.network = true;
            if (m_networkHistoryActive)
                m_stop.request_stop();
            m_networkHistoryPending = false;
            m_networkLastStart.reset();
            m_networkPauseBreak = true;
        }
    }
    if ((m_graphs.gpu && !next.gpu) || (m_graphs.otherGpus && !next.otherGpus)) {
        if (m_gpuHistoryActive)
            m_stop.request_stop();
        m_gpuHistoryPending = false;
        for (int i = 0; i < m_gpuStore.count(); ++i)
            if (!next.gpu || i != m_gpuStore.selected())
                leaveCard(i);
    }
    m_graphs = next;
    noteIntervals();
}

// How long a graph may now have to wait for its next reading.
void AboutWindow::noteIntervals()
{
    const int cadence = recordingCadence().count();
    if (m_graphs.gpu)
        m_gpuStore.noteInterval(std::max(cadence, int(pageInterval(Page::Gpu))));
    if (m_graphs.disk)
        m_diskStore.noteInterval(std::max(cadence, int(pageInterval(Page::Disk))));
    if (m_graphs.network)
        m_networkStore.noteInterval(std::max(cadence, int(pageInterval(Page::Network))));
}

bool AboutWindow::due(qint64 now, std::optional<qint64> last, int interval, bool regular, int cadence)
{
    return !last || (regular && cadence >= interval) || now < *last || now - *last >= interval * 85 / 100;
}

void AboutWindow::queueHistories(const SampleTask *primary)
{
    m_regularHistories = primary && primary->kind == SampleKind::Regular;
    m_historyCadence = primary ? primary->cadence : recordingCadence();
    // A page read can finish after a hide. Do not read its devices again
    // in the follow-up batch even if this tick counts as a regular one.
    const bool full = !m_visibleSampling && primary && !primary->background && !primary->deferDevices;
    m_sampledCard = full && primary->page == Page::Gpu ? primary->gpuIndex : -1;
    m_networkHistoryPending = !(full && primary->page == Page::Network)
        && recordNetwork() && (m_page != Page::Network || !m_samplingCadence)
        && (m_networkResyncPending || !m_networkStore.inventory().adapters.isEmpty());
    m_diskHistoryPending = !(full && primary->page == Page::Disk) && recordDisk() && !showsDisks()
        && !m_diskStore.inventory().disks.isEmpty();
    m_gpuHistoryPending = recordOtherGpus() && m_gpuStore.count();
}

void AboutWindow::startHistories()
{
    // Run after the foreground result. Only one worker may own the buffers.
    if (std::exchange(m_gpuHistoryPending, false) && recordOtherGpus()) {
        SampleTask task;
        task.kind = SampleKind::GpuHistory;
        task.page = Page::Gpu;
        const int interval = int(pageInterval(Page::Gpu));
        task.cadence = std::max(m_historyCadence, std::chrono::milliseconds(interval));
        task.started = std::chrono::duration_cast<std::chrono::milliseconds>(m_cpuCollector->now().boottime).count();
        m_gpuBatch.clear();
        for (int i = 0; i < m_gpuStore.count(); ++i) {
            const auto &session = m_gpuSessions[i];
            if (i == m_sampledCard || !backgroundGpu(i)
                || !due(task.started, session.lastStart, interval, m_regularHistories,
                        m_historyCadence.count()))
                continue;
            IntelRequest request;
            request.source = m_gpuStore.choice(i).source;
            if (session.helper)
                request.totals = session.helper->totals();
            m_gpuBatch.push_back({i, session.visit, request, {}});
        }
        if (!m_gpuBatch.empty()) {
            m_gpuHistoryActive = true;
            dispatchSample(task);
            return;
        }
    }
    // One task for both. A second one would cost more than reading the disks.
    const bool network = std::exchange(m_networkHistoryPending, false) && recordNetwork();
    const bool disks = std::exchange(m_diskHistoryPending, false) && recordDisk();
    if (!network && !disks)
        return;
    SampleTask task;
    task.started = std::chrono::duration_cast<std::chrono::milliseconds>(m_cpuCollector->now().boottime).count();
    const auto isDue = [&](const std::optional<qint64> &last, Page page) {
        return due(task.started, last, int(pageInterval(page)), m_regularHistories, m_historyCadence.count());
    };
    const auto cadence = [&](Page page) {
        return std::max(m_historyCadence, std::chrono::milliseconds(int(pageInterval(page))));
    };
    m_networkHistoryActive = network && isDue(m_networkLastStart, Page::Network);
    m_diskHistoryActive = disks && isDue(m_diskLastStart, Page::Disk);
    if (!m_networkHistoryActive && !m_diskHistoryActive)
        return;
    task.kind = m_networkHistoryActive ? SampleKind::NetworkHistory : SampleKind::DiskHistory;
    task.page = m_networkHistoryActive ? Page::Network : Page::Disk;
    task.cadence = cadence(task.page);
    if (m_networkHistoryActive)
        task.resyncNetwork = std::exchange(m_networkResyncPending, false);
    if (m_diskHistoryActive) {
        task.diskCadence = cadence(Page::Disk);
        if (std::exchange(m_disksPending, false))
            task.disks = m_diskStore.inventory();
    }
    dispatchSample(task);
}

void AboutWindow::applyGpu(const GpuSnapshot &sample, quint64 visit, int cadence, bool foreground,
                           bool point, qint64 start)
{
    const int index = sample.index;
    auto &session = m_gpuSessions[index];
    if (visit != session.visit || !recordGpu()
        || (foreground ? index != m_gpuStore.selected() : !backgroundGpu(index)))
        return;
    const auto previous = m_gpuStore.choice(index);
    // A refused background probe schedules the next probe, but cannot count
    // as a point on first visit. A full AMD reading does not test sleep policy.
    session.needsPoint = sample.state == GpuState::Unavailable || sample.state == GpuState::Gone;
    if (!foreground || sample.driver != u"amdgpu")
        session.unavailable = session.needsPoint;
    if (point)
        session.lastStart = start;
    if (foreground)
        m_gpuPage->apply(sample, cadence, false, point);
    else
        m_gpuStore.apply(sample, cadence, true, point);
    const auto choice = m_gpuStore.choice(index);
    if (foreground && m_settingsMenu && m_settingsMenu->isVisible() && previous.missing != choice.missing)
        static_cast<SettingsMenu *>(m_settingsMenu)->syncIntel();
    if (choice.source != IntelSource::Whole) {
        if (session.helper)
            session.helper->stop();
        return;
    }
    if (sample.mayStart && (!session.helper || !session.helper->running())) {
        if (!session.helper) {
            session.helper = std::make_unique<GpuHelper>();
            connect(session.helper.get(), &GpuHelper::failed, this, [this, index] {
                chooseIntel(index, IntelSource::Apps, true);
            });
        }
        session.helper->start(sample.helperPath, *m_gpuStore.intelCard(index));
    }
}

void AboutWindow::drainSamples()
{
    if (m_refreshActive || serveCounterStop() || !recording())
        return;
    if (m_immediateSamplePending)
        refresh();
    else if (m_processKeepPending)
        refreshProcessesAfterAction();
    else if (m_coreReadPending)
        refreshCoreTemperatures();
    else if (std::exchange(m_regularSamplePending, false))
        refresh();
    else if (m_page == Page::Gpu && m_gpuPending && m_samplingCadence && devicesReady())
        refreshGpu();
    else
        startHistories();
}

void AboutWindow::updateDisplay()
{
    auto result = m_watcher.result();
    m_refreshActive = false;
    m_gpuHistoryActive = m_networkHistoryActive = m_diskHistoryActive = false;
    applyResult(result);
    // A reading started before the interval grew, by hiding or a setting,
    // must not leave the shorter one as its graph's limit for a gap.
    noteIntervals();
    stopIfNothingRecords();
    // Includes all early returns, in particular the Applications layout.
    drainSamples();
}

// The rows and what is said about them, also after an action (#767).
void AboutWindow::applyProcesses(const Refresh &result)
{
    if (std::exchange(m_processesStalled, result.processesStalled) != result.processesStalled)
        showProcessNotice();
    if (!result.processes)
        return;
    showAppInfo(result.appInfo);
    m_processPage->applySample(*result.processes);
}

void AboutWindow::applyResult(Refresh &result)
{
    const auto &task = result.task;
    if (task.kind == SampleKind::StopCounters)
        return;
    const bool immediate = task.kind == SampleKind::Seed || result.seeded;
    if (task.kind == SampleKind::GpuHistory) {
        if (!task.stop.stop_requested()) {
            for (const auto &reading : m_gpuBatch)
                if (reading.result)
                    applyGpu(*reading.result, reading.visit, task.cadence.count(), false, true, task.started);
        }
        return;
    }
    if (task.kind == SampleKind::DiskHistory || task.kind == SampleKind::NetworkHistory) {
        if (result.diskTime && recordDisk() && !m_stoppedInTask.disk)
            applyDisks(task, *result.diskTime, false);
        m_disksPending |= !result.diskTime && task.disks; // Never reached the worker.
        if (task.kind == SampleKind::DiskHistory)
            return;
        if (task.stop.stop_requested() || !recordNetwork())
            m_networkResyncPending |= task.resyncNetwork;
        else
            applyNetwork(task, *result.sampleTime, false);
        return;
    }
    // Stopping precise clocks on hide invalidates clock details, not the
    // usage counters captured by the same foreground reading.
    const bool hiddenResult = !m_visibleSampling && m_background && !task.background
        && (task.kind == SampleKind::Regular || task.kind == SampleKind::Seed);
    const bool stale = task.stop.stop_requested() || task.page != m_page
        || (!hiddenResult && ((task.precise && task.clockGeneration != m_clockGeneration)
                              || task.background != m_background));
    if (task.kind == SampleKind::ProcessKeep) {
        if (!stale)
            applyProcesses(result);
        return;
    }
    if (task.kind == SampleKind::CoreTemperatures) {
        m_coreReadActive = false;
        if (!stale && !m_coreReadPending && result.cpu) {
            updateCoreTemperatureSensors(*result.cpu);
            m_cpuPage->setTemperatureSensorPresence(*result.cpu);
            if (m_hasCoreTemperatureSensors)
                m_coreTemperatures = std::move(result.cpu->cpus);
            m_cpuPage->setCoreReadings(&*m_machine, m_cpuReadings, m_cpuReadingsRegular, m_coreTemperatures);
        }
        return;
    }
    if (stale || (task.page == Page::Network && !result.sampleTime))
        m_networkResyncPending |= task.resyncNetwork;
    m_disksPending |= !result.diskTime && task.disks; // Never reached the worker.
    if (stale) {
        if (result.graphPoint && result.graphPoint->breakBefore)
            m_usageBreakPending = true;
        return;
    }
    if (result.seeded) {
        if (task.resetUsage) {
            m_resetUsageOnNextSample = false;
            m_usageBreakPending = true;
        }
        if (task.resetPower)
            m_resetPowerOnNextSample = false;
    }
    // Without apps nothing was refreshed, so the next update still has to (#771).
    if (task.pssMode == MemoryCollector::PssMode::Refresh && result.memory && result.memory->appsKnown)
        m_refreshPssOnNextSample = false;
    if (result.machine) {
        ++m_counters.machineInfoTransfers;
        if (!m_machine) {
            m_machine = std::move(*result.machine);
            m_machineUiPending = true;
        }
    }
    // A seed can add or remove the split without adding a history point.
    // Keep that decision for synchronous page returns and resumes.
    if (result.usageRead)
        m_pCapacity = result.pCapacity;
    if (result.graphPoint && recordCpu() && !m_stoppedInTask.cpu) {
        if (result.graphPoint->p && std::exchange(m_usageBreakPending, false))
            result.graphPoint->breakBefore = true;
        m_cpuHistory.append(*result.graphPoint);
        m_currentUsageSample = result.usageSample;
        m_currentPointHasSpeed = result.cpu.has_value();
    } else if (result.usageInterrupted) {
        m_currentUsageSample.reset();
    }
    if (result.memoryGraph && recordMemory() && !m_stoppedInTask.memory) {
        if (immediate) {
            // The seed restarts the cadence without adding a point. Carry a
            // suspend across the seed to the next valid point.
            const auto &now = result.memoryGraph->time;
            m_memoryResumeBreak |= m_memorySampleTime && sampleCrossedSuspend(*m_memorySampleTime, now);
            m_memorySampleTime = now;
        } else {
            appendMemoryPoint(*result.memoryGraph, task.cadence);
        }
    }
    if (task.kind == SampleKind::Seed || task.kind == SampleKind::Regular) {
        if (!m_firstResult && m_machine) {
            m_firstResult = true;
            m_gpuStore.prepareCards(m_machine->gpus);
            m_gpuSessions.resize(m_gpuStore.count());
            m_gpuBatch.reserve(m_gpuStore.count());
            syncGraphs();
            if (m_gpuPage && m_visibleSampling && !task.background && !m_machineUiPending)
                m_gpuPage->showCards();
        }
        if (hiddenResult) {
            if (result.gpu)
                applyGpu(*result.gpu, task.gpuVisit, task.cadence.count(), false, task.due, task.started);
            if (task.page == Page::Network && !task.deferDevices && result.sampleTime && recordNetwork()
                && !m_stoppedInTask.network)
                applyNetwork(task, *result.sampleTime, false);
            if (result.diskTime && recordDisk() && !m_stoppedInTask.disk)
                applyDisks(task, *result.diskTime, false);
        } else if (devicesReady() && task.deferDevices && !task.background) {
            m_immediateSamplePending = true;
        }
        queueHistories(&task);
    }
    // Even the first machine snapshot waits for a foreground task to
    // populate widgets. Network may not have a capture at all yet.
    if (task.background || hiddenResult)
        return;
    bool textChanged = false;
    const bool atOpeningSize = !m_openingSize.isEmpty() && size() == m_openingSize;
    if (std::exchange(m_machineUiPending, false)) {
        if (m_gpuPage)
            m_gpuPage->showCards();
        m_banner->setToolTip(textTooltip(m_machine->bannerName));
        m_bannerDirty = true;
        showDesktop();
        if (m_machine->cpuThreads && *m_machine->cpuThreads > 0
            && *m_machine->cpuThreads != m_cpuColumns) {
            m_cpuColumns = *m_machine->cpuThreads;
            if (atOpeningSize) {
                m_correctOpeningWidth = true;
            }
            scheduleLayout(true);
        }
        textChanged = true;
    }
    if (task.page == Page::Processes) {
        m_processEntryPending &= !result.processes;
        applyProcesses(result);
    }
    if (result.gpu)
        applyGpu(*result.gpu, task.gpuVisit, task.cadence.count(), true, task.due, task.started);
    if (task.page == Page::Network && !task.deferDevices && result.sampleTime)
        applyNetwork(task, *result.sampleTime, true);
    if (result.diskTime && !m_stoppedInTask.disk)
        applyDisks(task, *result.diskTime, true);
    if (result.memoryPage) {
        if (task.reopenMemory)
            m_memoryReopenPending = false;
        const auto end = result.sampleTime
            ? std::chrono::duration_cast<std::chrono::milliseconds>(result.sampleTime->boottime).count()
            : cpuHistoryTimeMs();
        m_memoryPage->setSnapshot(*result.memoryPage, end);
    }
    if (result.cpu) {
        if (task.precise) {
            const auto &cpu = *result.cpu;
            const auto status = cpu.counterAttempt;
            const auto &policy = cpu.clockPolicy;
            const bool changed = policy.observed && (policy.support != m_clockPolicy.support || policy.live != m_clockPolicy.live);
            if (m_counterAccess != cpu.counterAccess || m_counterStatus != status || m_clockPolicy != policy) {
                m_clockPolicy = policy;
                m_counterAccess = cpu.counterAccess;
                m_counterStatus = status;
                // A seed requested by a dialog read must not feed the same
                // disagreement straight back into another stop/seed pair.
                if (changed && !(immediate && task.clockPolicy.observed)
                    && m_preferences && m_preferences->isVisible())
                    m_preferences->refreshPolicy();
                updateClockPreferences();
            }
        }
        updateCpuPage(&*result.cpu, !immediate);
    }
    const bool firstAppHardware = result.memory && m_machine && !m_appHardwareApplied;
    if (firstAppHardware) {
        m_appHardwareApplied = true;
        populateHardware();
        textChanged = true;
    }
    if (!result.memory) {
        if (textChanged)
            scheduleLayout(false);
        return;
    }
    const auto &memory = *result.memory;
    const QString totalText = memory.total ? readableSize(*memory.total) : tr("Unavailable");
    const QString availableText = memory.available ? readableSize(*memory.available) : tr("Unavailable");
    if (m_total->text() != totalText) {
        m_total->setText(totalText);
        textChanged = true;
    }
    if (m_available->text() != availableText) {
        m_available->setText(availableText);
        textChanged = true;
    }
    QString swapDetails;
    QString newSwapText;
    if (!memory.swaps) {
        newSwapText = tr("Unavailable");
    } else if (memory.swaps->isEmpty()) {
        newSwapText = tr("Off");
    } else if (memory.swaps->size() == 1) {
        newSwapText = swapDescription(memory.swaps->front());
        swapDetails = textTooltip(memory.swaps->front().path);
    } else {
        const quint64 total = std::accumulate(memory.swaps->cbegin(), memory.swaps->cend(), quint64(0),
            [](quint64 sum, const SwapDevice &swap) {
                constexpr quint64 maxKib = std::numeric_limits<quint64>::max();
                return swap.kib > maxKib - sum ? maxKib : sum + swap.kib;
            });
        QStringList breakdown;
        for (const auto &swap : *memory.swaps) {
            breakdown.append(tr("%1 · %2").arg(swap.path, swapDescription(swap)).toHtmlEscaped());
        }
        newSwapText = tr("%1 on %n devices", nullptr, int(memory.swaps->size())).arg(readableSize(total));
        swapDetails = u"<qt>"_s + breakdown.join(u"<br>"_s) + u"</qt>"_s;
    }
    if (m_swap->toolTip() != swapDetails) {
        m_swap->setToolTip(swapDetails);
    }
    if (m_swapText != newSwapText) {
        m_swapText = newSwapText;
        setElidedText(m_swap, m_swapText);
        textChanged = true;
    }
    showAppInfo(result.appInfo);
    if (!memory.appsKnown) { // The last rows stay.
        if (textChanged)
            scheduleLayout(false);
        return;
    }
    const auto selected = m_apps->selectionModel()->selectedRows();
    const QPersistentModelIndex previous = selected.isEmpty() ? QModelIndex() : selected.front();
    if (!immediate)
        m_model->setCpuMeasuring(false);
    m_model->setIconScale(devicePixelRatioF()); // The first one can differ from that of a new window.
    // After a stall there are no figures to keep, whichever update comes first (#774).
    const bool sameSeries = std::exchange(m_appCpuSeries, memory.cpuSeries) == memory.cpuSeries;
    m_model->update(std::move(result.memory->apps), memory.total, result.preserveAppCpu && sameSeries);
    if (firstAppHardware && atOpeningSize) {
        const int neededHeight = targetHeightForFourRows();
        if (neededHeight > height()) {
            resize(width(), neededHeight);
            m_openingSize = size();
        }
    }
    if (!selected.isEmpty() && !previous.isValid()) {
        // The view can advance to the next row when the selected app exits.
        m_apps->selectionModel()->clearSelection();
    }
    if (m_tasks) {
        updateApplicationActions();
        closeWindowsChanged(); // An open window can belong to a process that is new in a row.
    }
    if (textChanged) {
        scheduleLayout(false); // Changed text only; updateLayout() catches a grown layout minimum (#12).
    }
}
}
