// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procpage.h"
#include "memorysize_p.h"

#include <QApplication>
#include <QCollator>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
enum Column { Name, Pid, Status, Cpu, Memory, Threads, Application, ColumnCount };
constexpr std::array numericColumns{Pid, Cpu, Memory, Threads};

bool identityLess(const ProcessIdentity &a, const ProcessIdentity &b)
{
    return a.pid == b.pid ? a.startTime < b.startTime : a.pid < b.pid;
}

bool memoryEqual(const ProcessMemory &a, const ProcessMemory &b)
{
    return a.source == b.source && a.reason == b.reason && a.kib == b.kib;
}

class ProcessDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

private:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->textElideMode = index.column() == Name ? Qt::ElideMiddle : Qt::ElideRight;
    }
};
}

class ProcessModel final : public QAbstractTableModel
{
public:
    struct Entry {
        ProcessRow row;
        std::array<QString, ColumnCount> text;
        std::array<int, ColumnCount> widths{};
        QString accessibleMemory;
        QString pathTip;
        int cpuTenths = -1;
    };

    explicit ProcessModel(QObject *parent) : QAbstractTableModel(parent) {}

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : ColumnCount; }
    const Entry &entry(int row) const { return m_rows[row]; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section >= 0 && section < ColumnCount)
            return m_headers[section];
        return {};
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid())
            return {};
        const auto &item = entry(index.row());
        const int col = index.column();
        switch (role) {
        case Qt::DisplayRole:
            return item.text[col];
        case Qt::AccessibleTextRole:
            return col == Memory && !item.accessibleMemory.isEmpty() ? item.accessibleMemory : item.text[col];
        case Qt::TextAlignmentRole:
            if (std::ranges::find(numericColumns, col) != numericColumns.end())
                return int(Qt::AlignRight | Qt::AlignVCenter);
            break;
        case Qt::DecorationRole:
            if (col == Name) {
                if (const auto icon = m_icons.constFind(item.row.appIcon); icon != m_icons.cend())
                    return *icon;
            }
            break;
        case Qt::ToolTipRole:
            if (col == Name)
                return item.pathTip;
            if (col == Memory) {
                const auto &memory = item.row.memory;
                if (memory.source == ProcessMemorySource::Hidden)
                    return m_reasons[size_t(memory.reason)];
                if (memory.source == ProcessMemorySource::Rss)
                    return memory.reason == ProcessMemoryReason::RollupUnavailable
                        ? m_oldKernelRss : m_approximateRss;
            }
            break;
        }
        return {};
    }

    void apply(const QList<ProcessRow> &rows)
    {
        m_incoming.clear();
        m_incoming.reserve(size_t(rows.size()));
        for (const auto &row : rows)
            m_incoming.push_back(&row);
        std::ranges::sort(m_incoming, [](const ProcessRow *a, const ProcessRow *b) {
            return identityLess(a->identity, b->identity);
        });
        std::array<std::pair<int, int>, ColumnCount> changes;
        changes.fill({int(m_incoming.size()), -1});
        m_rows.reserve(m_incoming.size());
        auto next = m_incoming.begin();
        int pos = 0;
        while (next != m_incoming.end() || pos < rowCount()) {
            if (pos < rowCount() && (next == m_incoming.end()
                || identityLess(m_rows[pos].row.identity, (*next)->identity))) {
                beginRemoveRows({}, pos, pos);
                m_rows.erase(m_rows.begin() + pos);
                endRemoveRows();
            } else if (pos == rowCount() || identityLess((*next)->identity, m_rows[pos].row.identity)) {
                const auto &row = **next++;
                beginInsertRows({}, pos, pos);
                auto entry = m_rows.insert(m_rows.begin() + pos, Entry{});
                entry->row = row;
                format(*entry);
                endInsertRows();
                ++pos;
            } else {
                const uint columns = update(m_rows[pos], **next);
                for (int col = 0; col < ColumnCount; ++col) {
                    if (columns & (1u << col)) {
                        changes[col].first = std::min(changes[col].first, pos);
                        changes[col].second = pos;
                    }
                }
                ++next;
                ++pos;
            }
        }
        m_incoming.clear();
        // A numeric tick should not re-sort a Name or Application view.
        // Combine adjacent columns when they have the same changed rows.
        for (int col = 0; col < ColumnCount;) {
            const auto [first, last] = changes[col];
            int end = col;
            while (end + 1 < ColumnCount && changes[end + 1] == changes[col])
                ++end;
            if (last >= first)
                Q_EMIT dataChanged(index(first, col), index(last, end));
            col = end + 1;
        }
    }

    void clearCpu()
    {
        for (auto &entry : m_rows) {
            if (entry.row.cpuPercent) {
                entry.row.cpuPercent.reset();
                formatCpu(entry);
            }
        }
        if (!m_rows.empty())
            Q_EMIT dataChanged(index(0, Cpu), index(rowCount() - 1, Cpu));
    }

    int find(ProcessIdentity identity) const
    {
        const auto found = std::ranges::lower_bound(m_rows, identity, identityLess,
                                                  [](const Entry &entry) { return entry.row.identity; });
        return found != m_rows.end() && found->row.identity == identity ? int(found - m_rows.begin()) : -1;
    }

    std::array<int, ColumnCount> numericWidths() const
    {
        std::array<int, ColumnCount> widths{};
        for (const auto &entry : m_rows) {
            for (const int col : numericColumns)
                widths[col] = std::max(widths[col], entry.widths[col]);
        }
        return widths;
    }

    void reloadIcons()
    {
        m_icons.clear();
        for (const auto &entry : m_rows)
            ensureIcon(entry.row.appIcon);
        if (!m_rows.empty())
            Q_EMIT dataChanged(index(0, Name), index(rowCount() - 1, Name), {Qt::DecorationRole});
    }

    void reformat(const QLocale &locale, const QFont &font)
    {
        m_locale = locale;
        m_metrics = QFontMetrics(font);
        m_headers = {ProcessPage::tr("Name"), ProcessPage::tr("PID"), ProcessPage::tr("Status"),
                     ProcessPage::tr("CPU"), ProcessPage::tr("Memory"), ProcessPage::tr("Threads"),
                     ProcessPage::tr("Application")};
        m_dash = ProcessPage::tr("—");
        m_unavailable = ProcessPage::tr("Unavailable");
        m_status.fill({});
        m_cpuDisplay.clear();
        m_reasons = {QString(), ProcessPage::tr("Process memory is locked."),
                     ProcessPage::tr("The process has no address space."),
                     ProcessPage::tr("This kernel does not provide proportional memory."),
                     ProcessPage::tr("Process memory could not be read."),
                     ProcessPage::tr("Process memory has not been measured yet.")};
        m_approximateRss = ProcessPage::tr("Approximate resident memory (RSS). This figure is larger because shared memory is counted in full.");
        m_oldKernelRss = m_reasons[size_t(ProcessMemoryReason::RollupUnavailable)] + u' ' + m_approximateRss;
        for (auto &entry : m_rows)
            format(entry);
        Q_EMIT headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
        if (!m_rows.empty())
            Q_EMIT dataChanged(index(0, 0), index(rowCount() - 1, ColumnCount - 1));
    }

private:
    void numeric(Entry &entry, Column col, QString value)
    {
        entry.widths[col] = m_metrics.horizontalAdvance(value);
        entry.text[col] = std::move(value);
    }

    void ensureIcon(const QString &name)
    {
        if (!name.isEmpty() && !m_icons.contains(name))
            m_icons.insert(name, QIcon::fromTheme(name));
    }

    const QString &status(char state)
    {
        auto &text = m_status[static_cast<unsigned char>(state)];
        if (text.isNull())
            text = processStatusLabel(state);
        return text;
    }

    static int cpuTenths(const ProcessRow &row)
    {
        return row.cpuPercent ? int(std::round(*row.cpuPercent * 10)) : -1;
    }

    void formatCpu(Entry &entry)
    {
        entry.cpuTenths = cpuTenths(entry.row);
        auto found = m_cpuDisplay.constFind(entry.cpuTenths);
        if (found == m_cpuDisplay.cend()) {
            const auto text = entry.cpuTenths < 0 ? m_dash
                : ProcessPage::tr("%1%").arg(m_locale.toString(entry.cpuTenths / 10.0, 'f', 1));
            found = m_cpuDisplay.insert(entry.cpuTenths, {text, m_metrics.horizontalAdvance(text)});
        }
        entry.text[Cpu] = found->text;
        entry.widths[Cpu] = found->width;
    }

    void formatMemory(Entry &entry)
    {
        const auto &memory = entry.row.memory;
        entry.accessibleMemory.clear();
        if (memory.source == ProcessMemorySource::Hidden) {
            numeric(entry, Memory, m_dash);
            return;
        }
        auto value = readableSize(memory.kib, m_locale, MemorySizeStyle::Graph);
        if (memory.source == ProcessMemorySource::Rss) {
            entry.accessibleMemory = ProcessPage::tr("approximately %1").arg(value);
            value = ProcessPage::tr("≈ %1").arg(value);
        }
        numeric(entry, Memory, std::move(value));
    }

    void formatPath(Entry &entry)
    {
        const auto &path = entry.row.programPath;
        entry.pathTip = path.isEmpty() ? m_unavailable : Qt::mightBeRichText(path)
            ? u"<qt>"_s + path.toHtmlEscaped() + u"</qt>"_s : path;
    }

    void format(Entry &entry)
    {
        entry.text[Name] = entry.row.name;
        auto pidLocale = m_locale;
        pidLocale.setNumberOptions(pidLocale.numberOptions() | QLocale::OmitGroupSeparator);
        numeric(entry, Pid, pidLocale.toString(entry.row.identity.pid));
        entry.text[Status] = status(entry.row.state);
        numeric(entry, Threads, m_locale.toString(entry.row.threads));
        entry.text[Application] = entry.row.appName;
        formatPath(entry);
        formatCpu(entry);
        formatMemory(entry);
        ensureIcon(entry.row.appIcon);
    }

    uint update(Entry &entry, const ProcessRow &row)
    {
        const auto &old = entry.row;
        const bool name = old.name != row.name;
        const bool path = old.programPath != row.programPath;
        const bool state = old.state != row.state;
        const bool threads = old.threads != row.threads;
        const bool memory = !memoryEqual(old.memory, row.memory);
        const bool app = old.appName != row.appName || old.appIcon != row.appIcon;
        const bool cpu = old.cpuPercent != row.cpuPercent;
        if (!(name || path || state || threads || memory || app || cpu))
            return 0;
        entry.row = row;
        uint changed = 0;
        if (name) {
            entry.text[Name] = row.name;
            changed |= 1u << Name;
        }
        if (path) {
            formatPath(entry);
            changed |= 1u << Name;
        }
        if (state) {
            entry.text[Status] = status(row.state);
            changed |= 1u << Status;
        }
        if (threads) {
            numeric(entry, Threads, m_locale.toString(row.threads));
            changed |= 1u << Threads;
        }
        if (cpu) {
            if (entry.cpuTenths != cpuTenths(row))
                formatCpu(entry);
            changed |= 1u << Cpu;
        }
        if (memory) {
            formatMemory(entry);
            changed |= 1u << Memory;
        }
        if (app) {
            entry.text[Application] = row.appName;
            ensureIcon(row.appIcon);
            changed |= (1u << Name) | (1u << Application);
        }
        return changed;
    }

    std::vector<Entry> m_rows;
    std::vector<const ProcessRow *> m_incoming;
    std::array<QString, ColumnCount> m_headers;
    std::array<QString, 256> m_status;
    std::array<QString, 6> m_reasons;
    QString m_dash, m_unavailable, m_approximateRss, m_oldKernelRss;
    QHash<QString, QIcon> m_icons;
    struct CpuDisplay { QString text; int width; };
    QHash<int, CpuDisplay> m_cpuDisplay;
    QLocale m_locale;
    QFontMetrics m_metrics{QFont()};
};

namespace
{
class ProcessProxy final : public QSortFilterProxyModel
{
public:
    explicit ProcessProxy(ProcessModel *model, QWidget *parent) : QSortFilterProxyModel(parent), m_model(model)
    {
        setSourceModel(model);
        setLocale(parent->locale());
    }

    void setQuery(const QString &query)
    {
        beginFilterChange();
        m_query = query.trimmed();
        bool valid = false;
        const auto pid = m_query.toUInt(&valid);
        m_pid = valid ? std::optional(pid) : std::nullopt;
        endFilterChange(Direction::Rows);
    }

    void setLocale(const QLocale &locale)
    {
        m_collator.setLocale(locale);
        m_collator.setCaseSensitivity(Qt::CaseInsensitive);
        invalidate();
    }

private:
    bool filterAcceptsRow(int source, const QModelIndex &) const override
    {
        const auto &row = m_model->entry(source).row;
        return m_query.isEmpty() || row.identity.pid == m_pid || row.name.contains(m_query, Qt::CaseInsensitive);
    }

    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override
    {
        const auto &a = m_model->entry(left.row());
        const auto &b = m_model->entry(right.row());
        const bool descending = sortOrder() == Qt::DescendingOrder;
        const auto compare = [](const auto &x, const auto &y) { return (y < x) - (x < y); };
        int order = 0;
        bool aMissing = false, bMissing = false;
        switch (left.column()) {
        case Pid: order = compare(a.row.identity.pid, b.row.identity.pid); break;
        case Threads: order = compare(a.row.threads, b.row.threads); break;
        case Cpu:
            aMissing = !a.row.cpuPercent;
            bMissing = !b.row.cpuPercent;
            order = compare(a.row.cpuPercent, b.row.cpuPercent);
            break;
        case Memory:
            aMissing = a.row.memory.source == ProcessMemorySource::Hidden;
            bMissing = b.row.memory.source == ProcessMemorySource::Hidden;
            if (!aMissing && !bMissing)
                order = compare(a.row.memory.kib, b.row.memory.kib);
            break;
        case Application:
            aMissing = a.text[Application].isEmpty();
            bMissing = b.text[Application].isEmpty();
            [[fallthrough]];
        default:
            order = m_collator.compare(a.text[left.column()], b.text[right.column()]);
            break;
        }
        if (aMissing != bMissing)
            return descending ? aMissing : bMissing;
        if (order)
            return order < 0;
        return descending ? identityLess(b.row.identity, a.row.identity) : identityLess(a.row.identity, b.row.identity);
    }

    ProcessModel *m_model;
    QCollator m_collator;
    QString m_query;
    std::optional<uint> m_pid;
};
}

ProcessPage::ProcessPage(QWidget *parent) : QWidget(parent), m_model(new ProcessModel(this)),
    m_proxy(new ProcessProxy(m_model, this)), m_filter(new QLineEdit(this)), m_table(new QTableView(this)),
    m_empty(new QLabel(tr("No matching processes"), m_table->viewport()))
{
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    setObjectName(u"processPage"_s);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_filter->setObjectName(u"processFilter"_s);
    m_filter->setPlaceholderText(tr("Filter processes"));
    m_filter->setAccessibleName(m_filter->placeholderText());
    m_filter->installEventFilter(this);
    auto *find = new QShortcut(QKeySequence::Find, this);
    find->setContext(Qt::WindowShortcut);
    connect(find, &QShortcut::activated, this, &ProcessPage::focusFilter);
    layout->addWidget(m_filter);
    m_table->setObjectName(u"processTable"_s);
    m_table->setAccessibleName(tr("Processes"));
    m_table->setItemDelegate(new ProcessDelegate(m_table));
    m_table->setModel(m_proxy);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_table->setShowGrid(false);
    m_table->setIconSize({16, 16});
    m_table->setWordWrap(false);
    m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setMinimumSectionSize(0);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setSortIndicator(Name, Qt::AscendingOrder);
    m_table->setSortingEnabled(true);
    m_table->viewport()->installEventFilter(this);
    m_empty->setObjectName(u"processEmpty"_s);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_empty->hide();
    layout->addWidget(m_table, 1);

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &query) {
        const QScopedValueRollback guard(m_restoring, true);
        static_cast<ProcessProxy *>(m_proxy)->setQuery(query);
        restoreSelection();
        updateEmptyState();
    });
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        if (m_restoring)
            return;
        const auto selected = m_table->selectionModel()->selectedRows();
        if (!selected.isEmpty())
            m_selected = m_model->entry(m_proxy->mapToSource(selected.first()).row()).row.identity;
        else
            m_selected.reset();
    });
    connect(m_table->horizontalHeader(), &QHeaderView::sortIndicatorChanged, this, [this] { fitColumns(); });
    m_table->verticalHeader()->setDefaultSectionSize(std::max(16, m_table->fontMetrics().height()) + 6);
    m_model->reformat(locale(), m_table->font());
    updateColumnMetrics();
    fitColumns();
}

void ProcessPage::applySample(const QList<ProcessRow> &rows)
{
    const QScopedValueRollback guard(m_restoring, true);
    m_model->apply(rows);
    restoreSelection();
    updateEmptyState();
    m_numericWidths = m_model->numericWidths();
    fitColumns();
}

void ProcessPage::clearCpu()
{
    const QScopedValueRollback guard(m_restoring, true);
    m_model->clearCpu();
    restoreSelection();
    m_numericWidths = m_model->numericWidths();
    fitColumns();
}

void ProcessPage::focusFilter()
{
    m_filter->setFocus(Qt::ShortcutFocusReason);
}

void ProcessPage::reloadIcons()
{
    m_model->reloadIcons();
}

void ProcessPage::restoreSelection()
{
    if (!m_selected)
        return;
    const int row = m_model->find(*m_selected);
    auto *selection = m_table->selectionModel();
    if (row < 0) {
        m_selected.reset();
        selection->clear();
        return;
    }
    const auto index = m_proxy->mapFromSource(m_model->index(row, Name));
    if (index.isValid()) {
        if (!selection->isRowSelected(index.row()))
            selection->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    } else {
        selection->clear();
    }
}

void ProcessPage::updateColumnMetrics()
{
    auto *header = m_table->horizontalHeader();
    const auto metrics = header->fontMetrics();
    for (const int col : numericColumns)
        m_headerWidths[col] = metrics.horizontalAdvance(m_model->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString());
    m_sortMarkWidth = header->style()->pixelMetric(QStyle::PM_HeaderMarkSize, nullptr, header);
    m_headerPadding = 2 * header->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
    m_numericWidths = m_model->numericWidths();
}

void ProcessPage::fitColumns(bool resizing)
{
    if (m_fitting)
        return;
    const QScopedValueRollback guard(m_fitting, true);
    auto *header = m_table->horizontalHeader();
    auto widths = m_numericWidths;
    constexpr std::array minimum{0, 46, 0, 49, 74, 54, 0};
    const int available = m_table->viewport()->width();
    int remaining = available;
    for (const int col : numericColumns) {
        // Reserve the arrow for the active sort. Cap translated headers so
        // the long text can elide and the other columns keep their space.
        const int cap = std::max(minimum[col], available / 6);
        const int titleWidth = m_headerWidths[col] + (header->sortIndicatorSection() == col ? m_sortMarkWidth : 0);
        widths[col] = std::min(cap, std::max(minimum[col], std::max(titleWidth, widths[col]) + m_headerPadding));
        remaining -= widths[col];
    }
    remaining = std::max(0, remaining);
    widths[Status] = remaining / 4;
    widths[Application] = remaining / 3;
    widths[Name] = remaining - widths[Status] - widths[Application];
    QSignalBlocker blocker(header);
    if (!resizing)
        blocker.unblock();
    for (int col = 0; col < ColumnCount; ++col) {
        if (header->sectionSize(col) != widths[col])
            header->resizeSection(col, widths[col]);
    }
}

void ProcessPage::updateEmptyState()
{
    m_empty->setVisible(m_proxy->rowCount() == 0 && !m_filter->text().isEmpty());
    if (!m_empty->isHidden())
        m_empty->raise();
}

bool ProcessPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_table->viewport() && event->type() == QEvent::Resize) {
        m_empty->setGeometry(m_table->viewport()->rect());
        fitColumns(true);
    }
    if (watched == m_filter && event->type() == QEvent::KeyPress && m_filter->hasFocus()
        && !QApplication::activePopupWidget()) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier && !m_filter->text().isEmpty()) {
            m_filter->clear();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ProcessPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    switch (event->type()) {
    case QEvent::LanguageChange:
        m_filter->setPlaceholderText(tr("Filter processes"));
        m_filter->setAccessibleName(m_filter->placeholderText());
        m_table->setAccessibleName(tr("Processes"));
        m_empty->setText(tr("No matching processes"));
        [[fallthrough]];
    case QEvent::LocaleChange:
    case QEvent::FontChange:
    case QEvent::StyleChange:
    case QEvent::PaletteChange: {
        const QScopedValueRollback guard(m_restoring, true);
        m_model->reformat(locale(), font());
        if (event->type() == QEvent::LocaleChange)
            static_cast<ProcessProxy *>(m_proxy)->setLocale(locale());
        m_table->verticalHeader()->setDefaultSectionSize(std::max(16, fontMetrics().height()) + 6);
        restoreSelection();
        updateColumnMetrics();
        fitColumns();
        break;
    }
    default:
        break;
    }
}
}
