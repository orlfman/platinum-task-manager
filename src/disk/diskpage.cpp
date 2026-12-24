// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskpage.h"
#include "ui/linegraph_p.h"
#include "ui/memorysize_p.h"
#include "ui/temperaturecolors_p.h"

#include <QAbstractTableModel>
#include <QComboBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
constexpr double KiB = 1024, MiB = KiB * 1024, GiB = MiB * 1024;

QString dash() { return u"—"_s; }

QString typeText(DiskType type)
{
    switch (type) {
    case DiskType::Nvme: return DiskPage::tr("NVMe SSD");
    case DiskType::SdCard: return DiskPage::tr("SD card");
    case DiskType::Emmc: return DiskPage::tr("eMMC");
    case DiskType::Virtual: return DiskPage::tr("Virtual disk");
    case DiskType::Usb: return DiskPage::tr("USB drive");
    case DiskType::HardDisk: return DiskPage::tr("Hard disk");
    case DiskType::Ssd: return DiskPage::tr("SSD");
    case DiskType::Unknown: break;
    }
    return {};
}

QString modelText(const Disk &disk)
{
    const auto model = shortDiskModel(disk.model);
    return model.isEmpty() ? disk.type == DiskType::Unknown ? DiskPage::tr("Unknown model") : typeText(disk.type) : model;
}

// One decimal below 100, so "615 GB of 3.6 TB" stays short.
QString volumeSize(quint64 bytes, const QLocale &locale)
{
    const auto unit = sizeUnit(ByteSize{bytes});
    const double value = double(bytes) / double(unit);
    const auto number = locale.toString(value, 'f', unit == 1 || value >= 99.95 ? 0 : 1);
    switch (unit) {
    case 1: return DiskPage::tr("%1 B").arg(number);
    case 1ULL << 10: return DiskPage::tr("%1 KB").arg(number);
    case 1ULL << 20: return DiskPage::tr("%1 MB").arg(number);
    case 1ULL << 30: return DiskPage::tr("%1 GB").arg(number);
    default: return DiskPage::tr("%1 TB").arg(number);
    }
}

QString volumeName(const QString &name)
{
    return name.isEmpty() ? DiskPage::tr("Removable volume") : name;
}

QString volumeText(const DiskVolume &volume, const QLocale &locale)
{
    if (!volume.space)
        return {};
    const auto sizes = DiskPage::tr("%1 of %2").arg(volumeSize(volume.space->used, locale), volumeSize(volume.space->bytes, locale));
    return volume.percent() ? DiskPage::tr("%1 (%2%)").arg(sizes, locale.toString(*volume.percent())) : sizes;
}

// The disk is the one the volume is shown for. Only a filesystem's own row may
// give its whole path, which can have the user's name in it.
QString volumeTip(const DiskVolume &volume, const DiskId &disk, const DiskInventory &inventory, const QLocale &locale,
                  bool wholePath)
{
    QStringList lines{wholePath && !volume.path.isEmpty() ? volume.path : volumeName(volume.name)};
    if (!volume.type.isEmpty())
        lines << DiskPage::tr("Type: %1").arg(volume.type);
    if (volume.space)
        lines << DiskPage::tr("%1 available").arg(volumeSize(volume.space->available, locale));
    QStringList others;
    for (qsizetype i = 0; i < inventory.disks.size(); ++i) {
        const auto &id = inventory.disks[i].id;
        if (id != disk && volume.disks.contains(id))
            others << DiskPage::tr("Disk %1").arg(locale.toString(i + 1));
    }
    if (!others.isEmpty())
        lines << DiskPage::tr("Shared with %1").arg(locale.createSeparatedList(others));
    if (volume.moreDisks)
        lines << DiskPage::tr("Other disks may be part of it.");
    return lines.join(u'\n');
}

// The usage steps of drivehealth 8858ebc, usage_paint(), in the colours the
// scheme has. The percentage is always there as text.
class UsageColors
{
public:
    void update(const QPalette &palette)
    {
        const KColorScheme scheme(QPalette::Active, KColorScheme::View);
        const auto neutral = scheme.foreground(KColorScheme::NeutralText).color();
        const auto negative = scheme.foreground(KColorScheme::NegativeText).color();
        const auto between = QColor((neutral.red() + negative.red()) / 2, (neutral.green() + negative.green()) / 2,
                                    (neutral.blue() + negative.blue()) / 2);
        m_steps = {palette.color(QPalette::Active, QPalette::Highlight), neutral, between, negative};
        m_frame = palette.color(QPalette::Active, QPalette::Mid);
        // Dark schemes can have a frame colour that doesn't show.
        m_track = palette.color(QPalette::Active, QPalette::WindowText);
        m_track.setAlpha(24);
    }

    void paint(QPainter &painter, QRect rect, int percent, Qt::LayoutDirection direction) const
    {
        const qreal line = 1 / painter.device()->devicePixelRatioF();
        const QRectF outer(rect);
        painter.fillRect(outer, m_track);
        for (const auto &edge : {QRectF(outer.left(), outer.top(), outer.width(), line),
                                 QRectF(outer.left(), outer.bottom() - line, outer.width(), line),
                                 QRectF(outer.left(), outer.top(), line, outer.height()),
                                 QRectF(outer.right() - line, outer.top(), line, outer.height())}) {
            painter.fillRect(edge, m_frame);
        }
        auto inner = outer.adjusted(line, line, -line, -line);
        const auto full = inner.width();
        const auto filled = percent <= 0 ? 0. : std::max(1., full * std::min(percent, 100) / 100);
        if (direction == Qt::RightToLeft)
            inner.setLeft(inner.right() - filled);
        else
            inner.setWidth(filled);
        painter.fillRect(inner, m_steps[percent >= 95 ? 3 : percent >= 85 ? 2 : percent >= 70 ? 1 : 0]);
    }

private:
    std::array<QColor, 4> m_steps;
    QColor m_frame, m_track;
};

constexpr int BarHeight = 8;

class UsageBar final : public QWidget
{
public:
    UsageBar()
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        m_colors.update(palette());
    }
    QSize sizeHint() const override { return {80, BarHeight}; }
    QSize minimumSizeHint() const override { return {24, BarHeight}; }

    void sync(int percent)
    {
        if (m_percent != percent) {
            m_percent = percent;
            update();
        }
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::PaletteChange) {
            m_colors.update(palette());
            update();
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        m_colors.paint(painter, {0, (height() - BarHeight) / 2, width(), BarHeight}, m_percent, layoutDirection());
    }

private:
    UsageColors m_colors;
    int m_percent = 0;
};
}

QString diskPercentText(double percent, const QLocale &locale)
{
    if (percent > 0 && percent < 1)
        return DiskPage::tr("< %1%").arg(locale.toString(1));
    return DiskPage::tr("%1%").arg(locale.toString(qRound(percent)));
}

QString diskRateText(double rate, const QLocale &locale)
{
    const double unit = rate >= GiB ? GiB : rate >= MiB ? MiB : KiB;
    const double value = rate / unit;
    const auto number = value < 1 ? locale.toString(0) : locale.toString(value, 'f', value < 9.95 ? 1 : 0);
    return unit == GiB ? DiskPage::tr("%1 GB/s").arg(number)
        : unit == MiB ? DiskPage::tr("%1 MB/s").arg(number) : DiskPage::tr("%1 KB/s").arg(number);
}

double diskRateCeiling(double peak)
{
    double unit = KiB;
    for (double step = 100;; ) {
        if (peak < step * unit)
            return step * unit;
        // 1, 2, 5, 10, 20, 50, 100, 200, 500, then 1 of the next unit.
        if (step == 500) {
            step = 1;
            unit *= 1024;
        } else {
            step *= step == 2 || step == 20 || step == 200 ? 2.5 : 2;
        }
    }
}

// The two times are whole milliseconds, so the average is only good for a
// decimal once enough requests share the error.
QString diskResponseText(const DiskResponse &response, const QLocale &locale)
{
    const bool precise = response.requests >= 20;
    const double smallest = precise ? 0.1 : 1;
    const int decimals = precise ? 1 : 0;
    return response.ms < smallest ? DiskPage::tr("< %1 ms").arg(locale.toString(smallest, 'f', decimals))
                                  : DiskPage::tr("%1 ms").arg(locale.toString(response.ms, 'f', decimals));
}

namespace
{
QString pointTip(const QString &age, const DiskPoint &point, const QLocale &locale)
{
    return DiskPage::tr("%1 s ago\nActive time: %2\nRead: %3\nWrite: %4")
        .arg(age, point.activePercent < 0 ? dash() : diskPercentText(point.activePercent, locale),
             diskRateText(point.readBytesPerSecond, locale), diskRateText(point.writtenBytesPerSecond, locale));
}
}

struct DiskPage::ActiveTime {
    using Point = DiskPoint;
    static constexpr int Lines = 1;
    static constexpr double MinimumScale = 100;
    static double value(const Point &point, int) { return point.activePercent; }
    static double ceiling(double) { return MinimumScale; }
    static QString scale(double ceiling, const QLocale &locale) { return diskPercentText(ceiling, locale); }
    static QString tip(const QString &age, const Point &point, const QLocale &locale) { return pointTip(age, point, locale); }
};

struct DiskPage::Transfer {
    using Point = DiskPoint;
    static constexpr int Lines = 2; // Read and Write.
    static constexpr double MinimumScale = 100 * KiB;
    static double value(const Point &point, int line) { return line ? point.writtenBytesPerSecond : point.readBytesPerSecond; }
    static double ceiling(double peak) { return diskRateCeiling(peak); }
    static QString scale(double ceiling, const QLocale &locale)
    {
        const double unit = ceiling >= GiB ? GiB : ceiling >= MiB ? MiB : KiB;
        const auto number = locale.toString(ceiling / unit, 'f', 0);
        return unit == GiB ? tr("%1 GB/s").arg(number) : unit == MiB ? tr("%1 MB/s").arg(number) : tr("%1 KB/s").arg(number);
    }
    static QString tip(const QString &age, const Point &point, const QLocale &locale) { return pointTip(age, point, locale); }
};

// One row per filesystem. Three fit, the rest scrolls.
class DiskPage::VolumeList final : public QScrollArea
{
public:
    static constexpr int VisibleRows = 3;

    VolumeList()
    {
        setObjectName(u"diskVolumes"_s);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto *contents = new QWidget;
        m_grid = new QGridLayout(contents);
        m_grid->setContentsMargins(0, 0, 0, 0);
        m_grid->setHorizontalSpacing(10);
        m_grid->setVerticalSpacing(0);
        m_grid->setColumnStretch(0, 2);
        m_grid->setColumnStretch(1, 5);
        m_grid->setAlignment(Qt::AlignTop);
        m_note = new QLabel;
        m_note->setObjectName(u"diskNotMounted"_s);
        m_grid->addWidget(m_note, 0, 0, 1, 3);
        setWidget(contents);
        // The page's background, not an item view's.
        viewport()->setAutoFillBackground(false);
        contents->setAutoFillBackground(false);
        updateFonts();
    }

    void sync(const DiskDetails &details, const DiskId &disk, const DiskInventory &inventory, const QLocale &locale)
    {
        const auto &volumes = details.volumes;
        const auto count = volumes ? volumes->size() : 0;
        while (qsizetype(m_rows.size()) < count) {
            const int row = int(m_rows.size());
            Row widgets{new DetailLabel, new UsageBar, new DetailLabel(Qt::AlignTrailing | Qt::AlignVCenter)};
            widgets.name->setObjectName(u"diskVolumeName"_s);
            widgets.text->setObjectName(u"diskVolumeText"_s);
            m_grid->addWidget(widgets.name, row, 0);
            m_grid->addWidget(widgets.bar, row, 1);
            m_grid->addWidget(widgets.text, row, 2);
            m_rows.push_back(widgets);
            fitRow(row);
        }
        for (size_t i = 0; i < m_rows.size(); ++i) {
            const auto &row = m_rows[i];
            const bool used = qsizetype(i) < count;
            row.name->setVisible(used);
            row.text->setVisible(used);
            row.bar->setVisible(used && volumes->at(qsizetype(i)).percent());
            fitRow(int(i));
            if (!used)
                continue;
            const auto &volume = volumes->at(qsizetype(i));
            const auto tip = volumeTip(volume, disk, inventory, locale, true);
            row.name->sync(volumeName(volume.name), tip);
            row.text->sync(volumeText(volume, locale), tip);
            row.bar->sync(volume.percent().value_or(0));
            row.bar->setToolTip(plainTooltip(tip));
        }
        m_note->setText(details.unplaced ? DiskPage::tr("Can't tell if it's mounted") : DiskPage::tr("Not mounted"));
        m_note->setToolTip(details.unplaced ? plainTooltip(DiskPage::tr("A storage pool is mounted, and it may be on this disk.")) : QString());
        m_note->setVisible(volumes && volumes->isEmpty());
        // Another disk's list starts at its beginning.
        if (m_disk != disk) {
            m_disk = disk;
            verticalScrollBar()->setValue(0);
        }
        // Hidden rows take no room, so the range shrinks with the list.
        m_grid->activate();
        widget()->updateGeometry();
        // Reachable by keyboard only when there is something to scroll to.
        setFocusPolicy(count > VisibleRows ? Qt::StrongFocus : Qt::NoFocus);
        // Keep the numbers off the scroll bar.
        const QMargins margins(0, 0, count > VisibleRows ? 8 : 0, 0);
        if (m_grid->contentsMargins() != margins)
            m_grid->setContentsMargins(margins);
    }

    // Room for the longest list of any disk, so switching moves nothing.
    void reserve(int rows)
    {
        m_reserved = std::clamp(rows, 1, VisibleRows);
        setFixedHeight(m_reserved * rowHeight());
    }

    void updateFonts()
    {
        verticalScrollBar()->setSingleStep(rowHeight());
        for (size_t i = 0; i < m_rows.size(); ++i)
            fitRow(int(i));
        m_grid->setRowMinimumHeight(0, rowHeight());
        // The numbers never shorten, the mount point does.
        m_grid->setColumnMinimumWidth(2, fontMetrics().horizontalAdvance(u"9999 MB of 9999 GB (100%)"_s));
        reserve(m_reserved);
    }

private:
    struct Row {
        DetailLabel *name;
        UsageBar *bar;
        DetailLabel *text;
    };
    int rowHeight() const { return fontMetrics().height() + 4; }
    // The first row also holds the note.
    void fitRow(int row)
    {
        const bool used = row == 0 || !m_rows[size_t(row)].name->isHidden();
        m_grid->setRowMinimumHeight(row, used ? rowHeight() : 0);
    }

    QGridLayout *m_grid;
    QLabel *m_note;
    std::vector<Row> m_rows;
    DiskId m_disk;
    int m_reserved = 1;
};

namespace
{
enum Column { Number, Model, ActiveColumn, ReadColumn, WriteColumn, Fullest, Columns };
constexpr int PercentRole = Qt::UserRole;
constexpr int CellMargin = 6;
constexpr int FullestMargin = 14; // Its text starts right after a right-aligned number.

class OverviewModel final : public QAbstractTableModel
{
public:
    struct Row {
        DiskId id;
        std::array<QString, Columns> text, tip;
        int percent = -1;
        bool operator==(const Row &) const = default;
    };

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : Columns; }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid())
            return {};
        const auto &row = m_rows[size_t(index.row())];
        const bool number = index.column() == ActiveColumn || index.column() == ReadColumn || index.column() == WriteColumn;
        switch (role) {
        case Qt::DisplayRole: return row.text[size_t(index.column())];
        case Qt::ToolTipRole: return plainTooltip(row.tip[size_t(index.column())]);
        case Qt::TextAlignmentRole: return int((number ? Qt::AlignTrailing : Qt::AlignLeading) | Qt::AlignVCenter);
        case Qt::AccessibleTextRole:
            return index.column() == Fullest && row.percent >= 0
                ? DiskPage::tr("%1, %2% full").arg(row.text[Fullest]).arg(row.percent) : row.text[size_t(index.column())];
        case PercentRole: return row.percent;
        default: return {};
        }
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal)
            return {};
        if (role == Qt::TextAlignmentRole) {
            const bool number = section == ActiveColumn || section == ReadColumn || section == WriteColumn;
            return int((number ? Qt::AlignTrailing : Qt::AlignLeading) | Qt::AlignVCenter);
        }
        if (section == Fullest && (role == Qt::ToolTipRole || role == Qt::AccessibleDescriptionRole)) {
            const auto text = DiskPage::tr("The most used partition on the disk. Excludes the boot partition, "
                                           "unless it's the only one.");
            return role == Qt::ToolTipRole ? plainTooltip(text) : text;
        }
        if (role != Qt::DisplayRole)
            return {};
        switch (section) {
        case Model: return DiskPage::tr("Disk");
        case ActiveColumn: return DiskPage::tr("Active");
        case ReadColumn: return DiskPage::tr("Read");
        case WriteColumn: return DiskPage::tr("Write");
        case Fullest: return DiskPage::tr("Fullest");
        default: return QString();
        }
    }

    void sync(std::vector<Row> rows)
    {
        const bool sameDisks = std::ranges::equal(rows, m_rows, {}, &Row::id, &Row::id);
        if (!sameDisks) {
            beginResetModel();
            m_rows = std::move(rows);
            endResetModel();
            return;
        }
        for (size_t i = 0; i < rows.size(); ++i) {
            for (size_t column = 0; column < Columns; ++column) {
                const bool changed = rows[i].text[column] != m_rows[i].text[column] || rows[i].tip[column] != m_rows[i].tip[column]
                    || (column == Fullest && rows[i].percent != m_rows[i].percent);
                if (!changed)
                    continue;
                m_rows[i].text[column] = rows[i].text[column];
                m_rows[i].tip[column] = rows[i].tip[column];
                if (column == Fullest)
                    m_rows[i].percent = rows[i].percent;
                const auto cell = index(int(i), int(column));
                emit dataChanged(cell, cell);
            }
        }
    }

    void headerChanged() { emit headerDataChanged(Qt::Horizontal, 0, Columns - 1); }
    DiskId id(int row) const { return m_rows[size_t(row)].id; }

private:
    std::vector<Row> m_rows;
};

// The filesystem and its percentage over a small bar.
class FullestDelegate final : public QStyledItemDelegate
{
public:
    explicit FullestDelegate(QWidget *view) : QStyledItemDelegate(view) { updateColors(view->palette()); }
    void updateColors(const QPalette &palette) { m_colors.update(palette); }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        const auto text = index.data(Qt::DisplayRole).toString();
        if (text.isEmpty())
            return;
        const int percent = index.data(PercentRole).toInt();
        const bool rtl = option.direction == Qt::RightToLeft;
        const auto area = option.rect.adjusted(rtl ? CellMargin : FullestMargin, 0, rtl ? -FullestMargin : -CellMargin, 0);
        const auto &metrics = option.fontMetrics;
        const auto role = option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text;
        const auto group = !(option.state & QStyle::State_Active) ? QPalette::Inactive : QPalette::Active;
        painter->save();
        painter->setPen(option.palette.color(group, role));
        const int height = percent < 0 ? metrics.height() : metrics.height() + 2 + BarHeight;
        QRect line(area.left(), area.top() + (area.height() - height) / 2, area.width(), metrics.height());
        if (percent < 0) {
            painter->drawText(line, int(QStyle::visualAlignment(option.direction, Qt::AlignLeading)) | Qt::AlignVCenter, text);
        } else {
            const auto number = DiskPage::tr("%1%").arg(option.locale.toString(percent));
            const int numberWidth = metrics.horizontalAdvance(number);
            const auto name = metrics.elidedText(text, Qt::ElideMiddle, line.width() - numberWidth - CellMargin);
            painter->drawText(line, int(QStyle::visualAlignment(option.direction, Qt::AlignLeading)) | Qt::AlignVCenter, name);
            painter->drawText(line, int(QStyle::visualAlignment(option.direction, Qt::AlignTrailing)) | Qt::AlignVCenter, number);
            m_colors.paint(*painter, {area.left(), line.bottom() + 3, area.width(), BarHeight}, percent, option.direction);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const int percent = index.data(PercentRole).toInt();
        const auto number = percent < 0 ? QString() : DiskPage::tr("%1%").arg(option.locale.toString(percent));
        return {option.fontMetrics.horizontalAdvance(index.data(Qt::DisplayRole).toString())
                    + option.fontMetrics.horizontalAdvance(number) + 2 * CellMargin + FullestMargin,
                option.fontMetrics.height() + BarHeight + 12};
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->text.clear(); // Drawn by paint().
    }

private:
    UsageColors m_colors;
};
}

class DiskPage::Overview final : public QTreeView
{
public:
    explicit Overview(DiskPage &page) : m_page(page)
    {
        setObjectName(u"diskOverview"_s);
        setRootIsDecorated(false);
        setItemsExpandable(false);
        setUniformRowHeights(true);
        setAlternatingRowColors(true);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setSelectionBehavior(QAbstractItemView::SelectRows);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        m_model = new OverviewModel;
        m_model->setParent(this);
        setModel(m_model);
        m_delegate = new FullestDelegate(this);
        setItemDelegateForColumn(Fullest, m_delegate);
        header()->setSectionsClickable(false);
        header()->setSectionsMovable(false);
        header()->setStretchLastSection(false);
        // By hand, or with a double click on a divider to fit the contents.
        header()->setSectionResizeMode(QHeaderView::Interactive);
        header()->setMinimumSectionSize(1);
        connect(header(), &QHeaderView::sectionResized, this, &Overview::columnDragged);
        connect(this, &QTreeView::clicked, this, [this](const QModelIndex &index) { open(index); });
    }

    void sync(std::vector<OverviewModel::Row> rows)
    {
        QStringList names;
        for (const auto &row : rows)
            names << row.text[Model] << row.text[Fullest];
        const bool renamed = names != m_names;
        m_names = std::move(names);
        m_model->sync(std::move(rows));
        if (!renamed)
            return;
        if (m_chosen)
            measureColumns();
        else
            resetColumns();
    }

    // As wide as their texts.
    void measureColumns()
    {
        const auto metrics = fontMetrics();
        const auto fit = [&](int sample, int column) {
            const auto title = m_model->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
            return std::max(sample, header()->fontMetrics().horizontalAdvance(title)) + 2 * CellMargin + 4;
        };
        const auto text = [&](const QString &sample, int column) { return fit(metrics.horizontalAdvance(sample), column); };
        int names = 0, mounts = metrics.horizontalAdvance(u"/mnt/storage"_s);
        for (qsizetype i = 0; i + 1 < m_names.size(); i += 2) {
            names = std::max(names, metrics.horizontalAdvance(m_names[i]));
            mounts = std::max(mounts, metrics.horizontalAdvance(m_names[i + 1]));
        }
        m_natural = {text(u"32"_s, Number), fit(names, Model), text(u"100%"_s, ActiveColumn),
            text(u"9999 MB/s"_s, ReadColumn), text(u"9999 MB/s"_s, WriteColumn)};
        m_naturalFullest = mounts + metrics.horizontalAdvance(u"100%"_s) + 2 * CellMargin + FullestMargin;
    }

    // Every column as wide as its texts, and Fullest gets the rest: a wider
    // window makes the bars longer (user, 2026-12-22).
    void resetColumns()
    {
        measureColumns();
        std::ranges::copy_n(m_natural.begin(), Fullest, m_widths.begin());
        m_chosenFullest.reset();
        m_chosen = false;
        fitColumns();
    }

    // The columns always fill the table exactly. Texts are cut off only when
    // the window has no room for them: first the empty part of columns that were
    // dragged wider goes, then the longer of the two names gives way, and a
    // number only when both names are down to a few letters.
    void fitColumns()
    {
        std::array<int, Columns> widths{};
        std::ranges::copy(m_widths, widths.begin());
        auto &model = widths[Model];
        const int least = 8 * letterWidth();
        int room = viewport()->width() - widths[Number] - widths[ActiveColumn] - widths[ReadColumn] - widths[WriteColumn];
        // The names may have been dragged smaller than their texts. That holds as
        // long as everything fits. In a narrower window the space they need
        // grows back by as much as is missing, so nothing jumps.
        const int chosen = std::min(m_naturalFullest, m_chosenFullest.value_or(m_naturalFullest));
        const int missing = std::max(0, model + chosen - room);
        const int fullest = std::min(m_naturalFullest, chosen + missing);
        const int names = std::min(2 * least, model + chosen + missing);
        const auto give = [&](int column, int wanted, int smallest) {
            auto &width = widths[size_t(column)];
            const int taken = std::clamp(wanted - room, 0, std::max(0, width - smallest));
            width -= taken;
            room += taken;
        };
        for (const int column : {Number, WriteColumn, ReadColumn, ActiveColumn})
            give(column, std::max(model + fullest, names), m_natural[size_t(column)]);
        for (const int column : {WriteColumn, ReadColumn, ActiveColumn})
            give(column, names, minimumColumn());
        if (model + fullest > room) {
            const int half = room / 2;
            model = std::max(fullest <= half ? room - fullest : std::min(model, half), minimumColumn());
        }
        widths[Fullest] = std::max(room - model, minimumColumn());
        // QTreeView would answer each change with a second paint from a timer,
        // after the one the resize causes anyway.
        const QSignalBlocker blocker(header());
        bool changed = false;
        for (int column = 0; column < Columns; ++column) {
            if (columnWidth(column) != widths[size_t(column)]) {
                setColumnWidth(column, widths[size_t(column)]);
                changed = true;
            }
        }
        if (changed)
            viewport()->update();
    }

    void retranslate()
    {
        m_model->headerChanged();
        resetColumns();
    }

    QSize minimumSizeHint() const override { return {0, 4 * fontMetrics().lineSpacing()}; }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QTreeView::resizeEvent(event);
        fitColumns();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && currentIndex().isValid()) {
            open(currentIndex());
            return;
        }
        QTreeView::keyPressEvent(event);
    }

    void focusInEvent(QFocusEvent *event) override
    {
        QTreeView::focusInEvent(event);
        if (event->reason() != Qt::MouseFocusReason && !currentIndex().isValid() && m_model->rowCount())
            setCurrentIndex(m_model->index(0, 0));
    }

    void changeEvent(QEvent *event) override
    {
        QTreeView::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
            m_delegate->updateColors(palette());
        else if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            resetColumns();
    }

private:
    // Not averageCharWidth(), which some fonts give about twice as large (#564).
    int letterWidth() const { return fontMetrics().horizontalAdvance(u'n'); }
    int minimumColumn() const { return 2 * CellMargin + 2 * letterWidth(); }

    // Dragging a divider changes the column before it. Fullest makes up for it,
    // so the others keep the widths they have.
    void columnDragged(int column, int before, int now)
    {
        if (m_dragging)
            return;
        const QScopedValueRollback dragging(m_dragging, true);
        if (column == Fullest) { // The table's own edge.
            setColumnWidth(column, before);
            return;
        }
        int others = 0;
        for (int i = 0; i < Fullest; ++i)
            others += i == column ? 0 : columnWidth(i);
        const int both = viewport()->width() - others;
        const int least = std::min(minimumColumn(), both / 2);
        const int width = std::clamp(now, least, both - least);
        setColumnWidth(column, width);
        setColumnWidth(Fullest, both - width);
        for (int i = 0; i < Fullest; ++i)
            m_widths[size_t(i)] = columnWidth(i);
        m_chosenFullest = both - width;
        m_chosen = true;
    }

    void open(const QModelIndex &index)
    {
        // The model may be reset by the selection.
        const auto id = m_model->id(index.row());
        m_page.select(id);
        m_page.m_switcher->setFocus();
    }

    DiskPage &m_page;
    OverviewModel *m_model;
    FullestDelegate *m_delegate;
    std::array<int, Fullest> m_widths{}; // Wanted, which a narrow window may not have room for.
    std::array<int, Fullest> m_natural{}; // As wide as their texts.
    int m_naturalFullest = 0;
    std::optional<int> m_chosenFullest; // What the last drag left for it.
    QStringList m_names;
    bool m_chosen = false, m_dragging = false;
};

DiskPage::DiskPage(DiskStore &store, QWidget *parent) : QWidget(parent), m_store(store)
{
    setObjectName(u"diskPage"_s);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_switcher = new QComboBox;
    m_switcher->setObjectName(u"diskSwitcher"_s);
    m_switcher->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_switcher->setMinimumContentsLength(14);
    m_switcher->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    layout->addWidget(m_switcher);
    const auto choose = [this](int index) {
        // All disks comes first.
        if (index == 0)
            selectAll();
        else if (index > 0 && index <= m_store.inventory().disks.size())
            select(m_store.inventory().disks[index - 1].id);
    };
    connect(m_switcher, &QComboBox::currentIndexChanged, this, choose);
    // Picking the disk that's already there is a choice as well, and only this
    // tells.
    connect(m_switcher, &QComboBox::activated, this, choose);

    m_views = new QStackedWidget;
    layout->addWidget(m_views, 1);
    m_empty = new QLabel;
    m_empty->setObjectName(u"diskEmpty"_s);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_views->addWidget(m_empty);

    auto *detail = new QWidget;
    m_views->addWidget(detail);
    auto *contents = new QVBoxLayout(detail);
    contents->setContentsMargins(0, 0, 0, 0);
    contents->setSpacing(4);
    auto *heading = new QHBoxLayout;
    m_title = new QLabel;
    m_title->setObjectName(u"diskType"_s);
    heading->addWidget(m_title);
    m_model = new DetailLabel(Qt::AlignTrailing | Qt::AlignVCenter);
    m_model->setObjectName(u"diskModel"_s);
    heading->addWidget(m_model, 1);
    contents->addLayout(heading);

    const auto plot = [contents](QLabel *&caption, QLabel *&scale, const QString &name) {
        auto *line = new QHBoxLayout;
        caption = new QLabel;
        caption->setObjectName(name + u"Caption"_s);
        line->addWidget(caption);
        scale = new QLabel;
        scale->setObjectName(name + u"Scale"_s);
        scale->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter);
        line->addWidget(scale, 1);
        auto *box = new QVBoxLayout;
        box->setSpacing(0);
        box->addLayout(line);
        contents->addLayout(box);
        return box;
    };
    auto *active = plot(m_activeCaption, m_activeScale, u"diskActive"_s);
    m_active = new LineGraph<ActiveTime>(m_activeScale, u"diskActiveGraph"_s);
    active->addWidget(m_active, 1);
    auto *rate = plot(m_rateCaption, m_rateScale, u"diskRate"_s);
    m_transfer = new LineGraph<Transfer>(m_rateScale, u"diskRateGraph"_s);
    rate->addWidget(m_transfer, 1);
    m_span = new QLabel;
    m_span->setObjectName(u"diskSpan"_s);
    rate->addWidget(m_span);
    contents->setStretchFactor(active, 2);
    contents->setStretchFactor(rate, 1);

    auto *columns = new QHBoxLayout;
    columns->setSpacing(12);
    auto *left = new QGridLayout;
    auto *right = m_facts = new QGridLayout;
    for (auto *grid : {left, right}) {
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(2);
        grid->setAlignment(Qt::AlignTop);
        columns->addLayout(grid, 1);
    }
    // Columns 0 and 2 hold the Read and Write legend marks, so the rows above
    // stay aligned with them.
    left->setColumnStretch(1, 1);
    left->setColumnStretch(3, 1);
    for (const bool write : {false, true})
        left->addWidget(new LegendMark(write, write ? u"diskWriteMark"_s : u"diskReadMark"_s), 2, 2 * int(write), 2, 1);
    right->setColumnStretch(0, 1);
    right->setColumnStretch(1, 1);
    constexpr std::array<const char *, Count> names{"diskActive", "diskResponse", "diskRead", "diskWrite", "diskCapacity",
        "diskTemperature", "diskTotalRead", "diskTotalWritten", "diskSystem"};
    for (int i = 0; i < Count; ++i) {
        const auto name = QLatin1StringView(names[size_t(i)]);
        auto *caption = m_captions[size_t(i)] = new DetailLabel;
        caption->setObjectName(name + u"ValueCaption"_s);
        auto *value = m_values[size_t(i)] = new DetailLabel;
        value->setObjectName(name + u"Value"_s);
        if (i < Capacity) {
            left->addWidget(caption, 2 * (i / 2), 1 + 2 * (i % 2));
            left->addWidget(value, 2 * (i / 2) + 1, 1 + 2 * (i % 2));
        } else {
            right->addWidget(caption, i - Capacity, 0);
            right->addWidget(value, i - Capacity, 1);
        }
    }
    contents->addLayout(columns);
    m_volumes = new VolumeList;
    contents->addWidget(m_volumes);

    m_overview = new Overview(*this);
    m_views->addWidget(m_overview);
    updateFonts();
    retranslate();
}

void DiskPage::setInventory(const DiskInventory &inventory)
{
    // The store may drop the ring the graphs are looking at.
    m_active->sync(nullptr, m_store.end());
    m_transfer->sync(nullptr, m_store.end());
    m_store.setInventory(inventory);
    rebuildSwitcher();
    showSelection();
}

void DiskPage::select(const DiskId &id)
{
    if (!m_store.select(id))
        return;
    rebuildSwitcher();
    showSelection();
    Q_EMIT selectionChanged();
}

void DiskPage::selectAll()
{
    if (!m_store.selectAll())
        return;
    rebuildSwitcher();
    showSelection();
    Q_EMIT selectionChanged();
}

void DiskPage::applySample(const std::vector<DiskReading> &readings, std::chrono::milliseconds cadence, bool detailsOnly,
                           bool suspended, qint64 end)
{
    m_store.applySample(readings, cadence, detailsOnly, suspended, end);
    if (m_store.expireDetails(end))
        showDetails();
    showReadings();
}

void DiskPage::setDetails(const std::map<DiskId, DiskDetails> &details)
{
    bool changed = false;
    for (const auto &[id, entry] : details)
        changed |= m_store.setDetails(id, entry);
    if (!changed)
        return;
    showTips();
    showDetails();
}

std::optional<qint64> DiskPage::expireDetails(qint64 now)
{
    if (m_store.expireDetails(now))
        showDetails();
    return m_store.nextExpiry();
}

void DiskPage::withholdSpace()
{
    if (m_store.forgetSpace())
        showDetails();
}

void DiskPage::showStore()
{
    m_attached = true;
    rebuildSwitcher();
    showSelection();
}

void DiskPage::detachHistory()
{
    m_attached = false;
    m_active->sync(nullptr, m_store.end());
    m_transfer->sync(nullptr, m_store.end());
}

QString DiskPage::diskTip(const Disk &disk) const
{
    QStringList lines{disk.model.isEmpty() ? modelText(disk) : disk.model};
    if (const auto &mount = m_store.details(disk.id).mainMount)
        lines << volumeName(*mount);
    return lines.join(u'\n');
}

void DiskPage::rebuildSwitcher()
{
    const auto &disks = m_store.inventory().disks;
    const QSignalBlocker blocker(m_switcher);
    m_switcher->clear();
    m_switcher->addItem(tr("All disks"));
    int current = 0;
    for (qsizetype i = 0; i < disks.size(); ++i) {
        m_switcher->addItem(tr("Disk %1").arg(locale().toString(i + 1)));
        m_switcher->setItemData(int(i + 1), plainTooltip(diskTip(disks[i])), Qt::ToolTipRole);
        if (m_store.selected() && m_store.selected()->id == disks[i].id)
            current = int(i + 1);
    }
    m_switcher->setCurrentIndex(current);
    m_switcher->setVisible(disks.size() > 1);
    const auto omitted = m_store.inventory().omitted;
    m_switcher->setToolTip(omitted ? tr("%n more disk(s) not shown", nullptr, omitted) : QString());
}

// The main mount point can arrive after the disk. The switcher keeps its
// items, because its list may be open.
void DiskPage::showTips()
{
    const auto &disks = m_store.inventory().disks;
    for (qsizetype i = 0; i < disks.size() && i + 1 < m_switcher->count(); ++i) {
        const auto tip = plainTooltip(diskTip(disks[i]));
        if (m_switcher->itemData(int(i + 1), Qt::ToolTipRole) != tip)
            m_switcher->setItemData(int(i + 1), tip, Qt::ToolTipRole);
    }
    if (const auto *disk = m_store.selected())
        m_model->sync(modelText(*disk), diskTip(*disk) + u'\n' + QString::fromLatin1(disk->kernelName));
}

void DiskPage::showSelection()
{
    const auto *disk = m_store.selected();
    m_views->setCurrentIndex(m_store.showsAll() ? 2 : disk ? 1 : 0);
    m_empty->setText(m_store.listed() ? tr("No disks found") : QString());
    if (disk) {
        const auto type = typeText(disk->type);
        m_title->setText(type);
        showTips();
        const auto counting = disk->counting.value_or(true);
        m_span->setText(counting ? tr("Over 2 minutes") : tr("This disk doesn't report activity"));
        setRow(Capacity, readableSize(ByteSize{disk->bytes}, locale()));
    }
    showReadings();
    showDetails();
}

void DiskPage::showReadings()
{
    const auto loc = locale();
    if (m_store.showsAll()) {
        std::vector<OverviewModel::Row> rows;
        rows.reserve(size_t(m_store.inventory().disks.size()));
        for (const auto &disk : m_store.inventory().disks) {
            auto &row = rows.emplace_back();
            row.id = disk.id;
            row.text[Number] = loc.toString(rows.size());
            row.text[Model] = modelText(disk);
            row.tip[Number] = row.tip[Model] = diskTip(disk);
            const auto &rates = m_store.series(disk.id)->rates;
            row.text[ActiveColumn] = rates && rates->activePercent ? diskPercentText(*rates->activePercent, loc) : dash();
            row.text[ReadColumn] = rates ? diskRateText(rates->readBytesPerSecond, loc) : dash();
            row.text[WriteColumn] = rates ? diskRateText(rates->writtenBytesPerSecond, loc) : dash();
            const auto &details = m_store.details(disk.id);
            if (const auto *fullest = details.fullest()) {
                row.text[Fullest] = volumeName(fullest->name);
                row.tip[Fullest] = volumeTip(*fullest, disk.id, m_store.inventory(), loc, false);
                row.percent = *fullest->percent();
            } else if (details.volumes && !details.volumes->isEmpty()) {
                row.text[Fullest] = dash();
            }
            if (details.fullestUncertain())
                row.tip[Fullest] += (row.tip[Fullest].isEmpty() ? QString() : u"\n"_s)
                    + tr("Some filesystems on this disk couldn't be checked.");
        }
        m_overview->sync(std::move(rows));
        return;
    }
    const auto *disk = m_store.selected();
    if (!disk)
        return;
    const auto &series = *m_store.series(disk->id);
    const auto &rates = series.rates;
    setRow(Active, rates && rates->activePercent ? diskPercentText(*rates->activePercent, loc) : dash(),
           tr("How much of the time this disk had something to do.\n"
              "Fast disks can do many things at once, so 100% doesn't always mean it's at its limit."));
    setRow(Response, rates && rates->response ? diskResponseText(*rates->response, loc) : dash(),
           tr("How long reads and writes took on average, waiting included."));
    setRow(Read, rates ? diskRateText(rates->readBytesPerSecond, loc) : dash());
    setRow(Write, rates ? diskRateText(rates->writtenBytesPerSecond, loc) : dash());
    const auto missing = series.totalsIncomplete ? u'\n' + tr("Some activity wasn't counted.") : QString();
    const bool cards = disk->exchangeableMedia && disk->type != DiskType::Usb;
    setRow(TotalRead, series.counters ? readableSize(ByteSize{series.counters->readBytes()}, loc) : dash(),
           (cards ? tr("How much has been read from the cards in this reader since boot, or since it was connected if that was later.")
                  : tr("How much has been read from this disk since boot, or since it was connected if that was later.")) + missing);
    setRow(TotalWritten, series.counters ? readableSize(ByteSize{series.counters->writtenBytes()}, loc) : dash(),
           (cards ? tr("How much has been written to the cards in this reader since boot, or since it was connected if that was later.")
                  : tr("How much has been written to this disk since boot, or since it was connected if that was later.")) + missing);
    if (m_attached) {
        m_active->sync(&series.history, m_store.end());
        m_transfer->sync(&series.history, m_store.end());
    }
}

void DiskPage::showDetails()
{
    if (m_store.showsAll()) {
        showReadings();
        return;
    }
    const auto *disk = m_store.selected();
    if (!disk)
        return;
    const auto loc = locale();
    const auto &details = m_store.details(disk->id);
    m_volumes->sync(details, disk->id, m_store.inventory(), loc);
    setRow(System, !disk->system ? QString() : *disk->system ? tr("Yes") : tr("No"));
    if (!details.temperature) {
        setRow(Temperature, {});
        reserveRows();
        return;
    }
    const auto &temperature = *details.temperature;
    const auto degrees = [&](int value) { return tr("%1 °C").arg(loc.toString(value)); };
    const auto level = temperature.level();
    QStringList tip;
    if (level == DiskTemperature::Level::Hot)
        tip << tr("This drive has reached its limit.");
    if (temperature.warning && temperature.critical)
        tip << tr("This drive's warning limit is %1 and its critical limit %2.")
                   .arg(degrees(*temperature.warning), degrees(*temperature.critical));
    else if (temperature.warning)
        tip << tr("This drive's warning limit is %1.").arg(degrees(*temperature.warning));
    else if (temperature.critical)
        tip << tr("This drive's critical limit is %1.").arg(degrees(*temperature.critical));
    auto *value = m_values[Temperature];
    auto colors = palette();
    if (level != DiskTemperature::Level::Normal) {
        const auto warnings = temperatureColors(palette(), KColorScheme::Window, QPalette::WindowText, QPalette::Window);
        for (const auto group : temperatureGroups)
            colors.setColor(group, QPalette::WindowText, warnings[group][level == DiskTemperature::Level::Hot]);
    }
    if (value->palette() != colors)
        value->setPalette(colors);
    setRow(Temperature, degrees(temperature.celsius), tip.join(u'\n'));
    value->setAccessibleDescription(tip.join(u' '));
    reserveRows();
}

// Room for the longest lists of any disk, so switching disks moves nothing.
void DiskPage::reserveRows()
{
    int volumes = 1;
    bool temperature = false, system = false;
    for (const auto &disk : m_store.inventory().disks) {
        const auto &details = m_store.details(disk.id);
        if (details.volumes)
            volumes = std::max(volumes, int(details.volumes->size()));
        temperature |= details.temperature.has_value();
        system |= disk.system.has_value();
    }
    m_volumes->reserve(volumes);
    const int missing = (temperature && m_values[Temperature]->isHidden()) + (system && m_values[System]->isHidden());
    const int height = m_values[Capacity]->sizeHint().height(), spacing = m_facts->verticalSpacing();
    m_facts->setRowMinimumHeight(Count - Capacity, missing * (height + spacing)); // An empty row gets no spacing of its own.
}

void DiskPage::setRow(Field field, const QString &value, const QString &tip)
{
    auto *label = m_values[size_t(field)];
    if (label->isHidden() != value.isEmpty()) {
        label->setVisible(!value.isEmpty());
        m_captions[size_t(field)]->setVisible(!value.isEmpty());
    }
    label->sync(value, tip);
}

void DiskPage::retranslate()
{
    m_switcher->setAccessibleName(tr("Disk"));
    m_activeCaption->setText(tr("Active time"));
    m_rateCaption->setText(tr("Transfer rate"));
    m_active->setAccessibleName(tr("Active time over 2 minutes"));
    m_transfer->setAccessibleName(tr("Read and write speed over 2 minutes"));
    m_activeScale->setAccessibleName(tr("Active time scale"));
    m_rateScale->setAccessibleName(tr("Transfer rate scale"));
    m_volumes->setAccessibleName(tr("Filesystems"));
    m_overview->setAccessibleName(tr("All disks"));
    m_overview->retranslate();
    const std::array<QString, Count> captions{tr("Active time"), tr("Response time"), tr("Read speed"), tr("Write speed"),
        tr("Capacity"), tr("Temperature"), tr("Data read"), tr("Data written"), tr("System disk")};
    for (size_t i = 0; i < Count; ++i)
        m_captions[i]->sync(captions[i]);
    rebuildSwitcher();
    showSelection();
    m_active->refreshText();
    m_transfer->refreshText();
}

void DiskPage::updateFonts()
{
    m_active->setMinimumHeight(4 * fontMetrics().lineSpacing());
    m_transfer->setMinimumHeight(2 * fontMetrics().lineSpacing());
    auto large = font();
    if (large.pointSizeF() > 0)
        large.setPointSizeF(large.pointSizeF() + 2);
    else
        large.setPixelSize(large.pixelSize() + 3);
    for (int i = 0; i < Capacity; ++i)
        m_values[size_t(i)]->setFont(large);
    m_volumes->updateFonts();
    reserveRows();
}

void DiskPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    switch (event->type()) {
    case QEvent::LanguageChange:
    case QEvent::LocaleChange:
        retranslate();
        break;
    case QEvent::FontChange:
    case QEvent::ApplicationFontChange:
    case QEvent::StyleChange:
        updateFonts();
        break;
    case QEvent::PaletteChange:
        showDetails();
        break;
    default:
        break;
    }
}
}
