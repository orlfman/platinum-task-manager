// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procpage.h"
#include "ui/iconfiles.h"
#include "ui/memorysize_p.h"

#include <QApplication>
#include <QCollator>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTimer>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QStyleOptionHeader>
#include <QTableView>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <csignal>
#include <tuple>
#include <unistd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
constexpr int IconSize = 16;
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
        if (orientation != Qt::Horizontal || section < 0 || section >= ColumnCount)
            return {};
        if (role == Qt::DisplayRole || (role == Qt::ToolTipRole && m_shortened[section]))
            return m_headers[section];
        return {};
    }

    // A heading that the view has to shorten keeps its full text in a tooltip.
    void setShortened(int section, bool shortened) { m_shortened[section] = shortened; }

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
            if (col == Status && terminalProcess(item.row.state))
                return ProcessPage::tr("Only the parent process can clear this process.");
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

    // The proxy places single rows in a list that it takes to be sorted, also when
    // only another column changed. So report the sort column first and add rows last (#685).
    void apply(const QList<ProcessRow> &rows, int sortColumn)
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
        bool added = false;
        while (next != m_incoming.end() || pos < rowCount()) {
            if (pos < rowCount() && (next == m_incoming.end()
                || identityLess(m_rows[pos].row.identity, (*next)->identity))) {
                beginRemoveRows({}, pos, pos);
                m_filesDropped |= IconFiles::isFile(m_rows[pos].row.appIcon);
                m_rows.erase(m_rows.begin() + pos);
                endRemoveRows();
            } else if (pos == rowCount() || identityLess((*next)->identity, m_rows[pos].row.identity)) {
                added = true;
                ++next;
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
        // A numeric tick should not re-sort a Name or Application view.
        // Combine adjacent columns when they have the same changed rows.
        for (const bool sorted : {true, false}) {
            for (int col = 0; col < ColumnCount;) {
                const auto [first, last] = changes[col];
                int end = col;
                while (end + 1 < ColumnCount && changes[end + 1] == changes[col])
                    ++end;
                if (last >= first && sorted == (col <= sortColumn && sortColumn <= end))
                    Q_EMIT dataChanged(index(first, col), index(last, end));
                col = end + 1;
            }
        }
        for (pos = 0; added && pos < int(m_incoming.size()); ++pos) {
            const auto &row = *m_incoming[pos];
            if (pos < rowCount() && m_rows[pos].row.identity == row.identity)
                continue;
            beginInsertRows({}, pos, pos);
            auto entry = m_rows.insert(m_rows.begin() + pos, Entry{});
            entry->row = row;
            format(*entry);
            endInsertRows();
        }
        m_incoming.clear();
        if (std::exchange(m_filesDropped, false))
            forgetFiles();
    }

    // Another app can use the same path later, with another picture (#733).
    // Only looked at when a row has lost its file (#746).
    void forgetFiles()
    {
        QSet<QString> used;
        for (const auto &entry : m_rows) {
            if (IconFiles::isFile(entry.row.appIcon))
                used.insert(entry.row.appIcon);
        }
        m_icons.removeIf([&](const auto &icon) {
            const auto &path = icon.key();
            if (!IconFiles::isFile(path) || used.contains(path))
                return false;
            m_missing.remove(path);
            m_files.forget(path);
            return true;
        });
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
        // Files are read again. Until then their pictures stay.
        m_icons.removeIf([this](const auto &icon) { return !IconFiles::isFile(icon.key()) || m_missing.contains(icon.key()); });
        for (auto icon = m_icons.cbegin(); icon != m_icons.cend(); ++icon)
            m_files.load(icon.key());
        for (const auto &entry : m_rows)
            ensureIcon(entry.row.appIcon);
        if (!m_rows.empty())
            Q_EMIT dataChanged(index(0, Name), index(rowCount() - 1, Name), {Qt::DecorationRole});
    }

    void setIconScale(qreal scale) { m_files.setScale(scale, m_icons); }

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
        if (name.isEmpty() || m_icons.contains(name))
            return;
        if (IconFiles::isFile(name)) {
            m_missing.insert(name);
            m_files.load(name);
        }
        m_icons.insert(name, QIcon::fromTheme(IconFiles::isFile(name) ? u"application-x-executable"_s : name));
    }

    void showFile(const QString &path, const QIcon &icon)
    {
        m_missing.remove(path);
        m_icons.insert(path, icon);
        const auto shows = [&](const Entry &entry) { return entry.row.appIcon == path; };
        const auto first = std::ranges::find_if(m_rows, shows);
        if (first == m_rows.end())
            return;
        const auto last = std::find_if(m_rows.rbegin(), m_rows.rend(), shows).base() - 1;
        Q_EMIT dataChanged(index(int(first - m_rows.begin()), Name), index(int(last - m_rows.begin()), Name), {Qt::DecorationRole});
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
        m_filesDropped |= app && IconFiles::isFile(old.appIcon);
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
        // A reading that shows the same number is kept but not reported.
        if (cpu && entry.cpuTenths != cpuTenths(row)) {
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
    std::array<bool, ColumnCount> m_shortened{};
    std::array<QString, 256> m_status;
    std::array<QString, 6> m_reasons;
    QString m_dash, m_unavailable, m_approximateRss, m_oldKernelRss;
    QHash<QString, QIcon> m_icons;
    QSet<QString> m_missing; // Files that show the general icon.
    bool m_filesDropped = false;
    IconFiles m_files{IconSize, [this](const QString &path, const QIcon &icon) { showFile(path, icon); }};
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
        return m_query.isEmpty() || row.identity.pid == m_pid || row.name.contains(m_query, Qt::CaseInsensitive)
            || row.appName.contains(m_query, Qt::CaseInsensitive);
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
            // By the displayed tenth, so rows only move when the number on screen changes.
            aMissing = a.cpuTenths < 0;
            bMissing = b.cpuTenths < 0;
            order = compare(a.cpuTenths, b.cpuTenths);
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

class ProcessView final : public QTableView
{
public:
    explicit ProcessView(ProcessPage *page) : QTableView(page), m_page(page) {}

protected:
    void contextMenuEvent(QContextMenuEvent *event) override
    {
        event->accept();
        if (event->reason() == QContextMenuEvent::Keyboard) {
            openSelectedMenu();
            return;
        }
        const auto pos = viewport()->mapFromGlobal(event->globalPos());
        const auto row = indexAt(pos).siblingAtColumn(Name);
        if (event->reason() != QContextMenuEvent::Mouse || !viewport()->rect().contains(pos)
            || !row.isValid() || m_page->m_action)
            return;
        selectionModel()->setCurrentIndex(row, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        const auto identity = m_page->m_selected;
        const auto anchor = event->globalPos();
        // The opening mouse press can still be dispatching on some platforms.
        QMetaObject::invokeMethod(this, [this, identity, anchor] {
            if (m_page->m_selected == identity)
                m_page->openMenu(anchor);
        }, Qt::QueuedConnection);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        const bool unmodified = event->modifiers() == Qt::NoModifier;
        if ((event->key() == Qt::Key_Menu && unmodified)
            || (event->key() == Qt::Key_F10 && event->modifiers() == Qt::ShiftModifier)) {
            if (!event->isAutoRepeat())
                openSelectedMenu();
        } else if (event->key() == Qt::Key_Delete && unmodified && hasFocus()) {
            if (!event->isAutoRepeat() && !QApplication::activePopupWidget() && !QApplication::activeModalWidget())
                m_page->startAction(ProcessPage::Action::EndProcess);
        } else {
            QTableView::keyPressEvent(event);
            return;
        }
        event->accept();
    }

private:
    void openSelectedMenu()
    {
        const auto rows = selectionModel()->selectedRows();
        if (!hasFocus() || rows.isEmpty() || m_page->m_action)
            return;
        const auto row = rows.first();
        scrollTo(row);
        const auto visible = visualRect(row).intersected(viewport()->rect());
        if (!visible.isEmpty())
            m_page->openMenu(viewport()->mapToGlobal(visible.bottomLeft()));
    }

    ProcessPage *m_page;
};

struct ProcessPage::ActionState {
    explicit ActionState(const ProcessRow &row, EndTaskSource files)
        : identity(row.identity), name(row.name), source(std::move(files)) {}

    ProcessIdentity identity;
    QString name;
    EndTaskSource source;
    std::shared_ptr<SignalGuard> guard = std::make_shared<SignalGuard>(std::stop_token{});
    QPointer<QMenu> menu;
    QPointer<QDialog> dialog;
    std::unique_ptr<QObject> job; // Of the step that is running.
    bool working() const { return bool(job); }
    bool wasTerminal = false;
    bool menuNamed = false;
    Action action = Action::EndProcess;
};

ProcessPage::ProcessPage(QWidget *parent) : QWidget(parent), m_model(new ProcessModel(this)),
    m_proxy(new ProcessProxy(m_model, this)), m_filter(new QLineEdit(this)), m_table(new ProcessView(this)),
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
    m_notice = new QLabel(this);
    m_notice->setObjectName(u"processNotice"_s);
    m_notice->setTextFormat(Qt::PlainText);
    m_notice->setWordWrap(true);
    m_notice->hide();
    layout->addWidget(m_notice);
    m_table->setObjectName(u"processTable"_s);
    m_table->setAccessibleName(tr("Processes"));
    m_table->setItemDelegate(new ProcessDelegate(m_table));
    m_table->setModel(m_proxy);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_table->setShowGrid(false);
    m_table->setIconSize({IconSize, IconSize});
    m_table->setWordWrap(false);
    m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setMinimumSectionSize(0);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setTextElideMode(Qt::ElideRight);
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
        validateActionTarget(true);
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
        validateActionTarget(true);
    });
    // A tight window has room for the arrow only where it is.
    connect(m_table->horizontalHeader(), &QHeaderView::sortIndicatorChanged, this, [this] { fitColumns(); });
    m_table->verticalHeader()->setDefaultSectionSize(std::max(16, m_table->fontMetrics().height()) + 6);
    m_model->reformat(locale(), m_table->font());
    updateColumnMetrics();
    fitColumns();
}

ProcessPage::~ProcessPage()
{
    if (m_action)
        m_action->guard->cancel();
}

template<class Work, class Done> void ProcessPage::runStep(Work work, Done done)
{
    m_action->job.reset(m_jobs.start(this, QString::number(m_action->identity.pid), m_action->guard, std::move(work),
                                     [this, done = std::move(done)](auto result) {
        std::ignore = m_action->job.release(); // It deletes itself.
        done(std::move(result));
    }));
}

void ProcessPage::setActions(std::function<EndTaskSource()> source, std::function<void()> quit)
{
    m_actionSource = std::move(source);
    m_quit = std::move(quit);
}

const ProcessRow *ProcessPage::selectedRow() const
{
    if (!m_selected)
        return nullptr;
    const int row = m_model->find(*m_selected);
    if (row < 0 || !m_proxy->mapFromSource(m_model->index(row, Name)).isValid())
        return nullptr;
    return &m_model->entry(row).row;
}

bool ProcessPage::shown(ProcessIdentity identity) const
{
    const int row = m_model->find(identity);
    return row >= 0 && m_proxy->mapFromSource(m_model->index(row, Name)).isValid();
}

void ProcessPage::openMenu(const QPoint &anchor)
{
    const auto *row = selectedRow();
    if (!row || m_action || !m_actionSource || !isVisible())
        return;
    m_action = std::make_unique<ActionState>(*row, m_actionSource());
    m_action->wasTerminal = terminalProcess(row->state);
    if (m_action->wasTerminal) {
        showMenu(anchor, false);
        return;
    }
    runStep([root = QFile::encodeName(m_action->source.procRoot), uid = m_action->source.uid, id = row->identity] {
        return ProcessCollector::commandLineAvailable(root, uid, id);
    }, [this, anchor](std::optional<bool> readable) {
        if (!readable) // The menu shows anyway. Whatever is chosen begins with a check of its own.
            m_action->guard = std::make_shared<SignalGuard>(std::stop_token{});
        showMenu(anchor, readable.value_or(false));
    });
}

void ProcessPage::setNotice(const QString &text, const QString &tip)
{
    m_notice->setText(text);
    m_notice->setToolTip(tip);
    m_notice->setVisible(!text.isEmpty());
}

void ProcessPage::showMenu(const QPoint &anchor, bool readable)
{
    auto *menu = new QMenu(this);
    m_action->menu = menu;
    menu->setObjectName(u"processMenu"_s);
    menu->setToolTipsVisible(true);
    auto *quit = menu->addAction(tr("Ask to Quit"), this, [this, menu] {
        if (m_action && m_action->menu == menu)
            startAction(Action::AskToQuit, true);
    });
    auto *end = menu->addAction(tr("End Process"), this, [this, menu] {
        if (m_action && m_action->menu == menu)
            startAction(Action::EndProcess, true);
    });
    auto *command = menu->addAction(tr("Show Command Line"), this, [this, menu] {
        if (m_action && m_action->menu == menu)
            startAction(Action::CommandLine, true);
    });
    const bool terminal = m_action->wasTerminal;
    const bool allowed = !terminal && m_action->identity.pid > 1 && m_action->source.openPidfd
        && m_action->source.sendSignal;
    for (auto *action : {quit, end}) {
        action->setEnabled(allowed);
        if (!allowed)
            action->setToolTip(terminal ? tr("Only the parent process can clear this process.")
                                        : tr("This process cannot be controlled."));
    }
    command->setEnabled(readable);
    if (!readable)
        command->setToolTip(tr("The command line is unavailable."));
    connect(menu, &QMenu::aboutToHide, this, [this, menu] {
        // QMenu hides before it dispatches triggered(). Keep the pin
        // through that dispatch and discard it after an unhandled dismissal.
        QTimer::singleShot(0, menu, [this, menu] {
            if (m_action && m_action->menu == menu) {
                m_action->menu = nullptr;
                if (!m_action->working() && !m_action->dialog)
                    finishAction();
            }
            menu->deleteLater();
        });
    });
    nameMenu(); // The row can have gone while the command was looked at.
    menu->popup(anchor);
}

// Without a row on screen the menu has to say which process it's for (#764).
void ProcessPage::nameMenu()
{
    if (!m_action || !m_action->menu || m_action->menuNamed || shown(m_action->identity))
        return;
    // At the end, so that no command moves away under the pointer.
    m_action->menuNamed = true;
    m_action->menu->addSeparator();
    m_action->menu->addAction(tr("%1 (PID %2)").arg(m_action->name, QString::number(m_action->identity.pid)))->setEnabled(false);
}

void ProcessPage::startAction(Action action, bool fromMenu)
{
    // A menu stays with the process it was opened for, even if the filter hides it
    // because app names can't be shown any more (#751).
    const int pinned = fromMenu && m_action ? m_model->find(m_action->identity) : -1;
    const auto *row = pinned >= 0 ? &m_model->entry(pinned).row : selectedRow();
    if (!row || !isVisible() || !m_actionSource || terminalProcess(row->state)
        || (action != Action::CommandLine && row->identity.pid <= 1))
        return;
    if (m_action) {
        if (!fromMenu || !m_action->menu || m_action->working() || m_action->dialog
            || m_action->guard->cancelled() || m_action->identity != row->identity)
            return;
    } else {
        // An action from an old popup must not start a new request.
        if (fromMenu)
            return;
        m_action = std::make_unique<ActionState>(*row, m_actionSource());
    }
    m_action->action = action;
    if (m_action->menu)
        m_action->menu->hide();

    if (action == Action::CommandLine) {
        runStep([root = QFile::encodeName(m_action->source.procRoot), uid = m_action->source.uid, id = m_action->identity] {
            return ProcessCollector::readCommandLine(root, uid, id);
        }, [this](std::optional<std::optional<QString>> text) {
            if (text && *text)
                showCommandLine(std::move(**text));
            else
                finishAction(ProcessActionResult::Unverified);
        });
        return;
    }
    runStep([source = m_action->source, id = m_action->identity, guard = m_action->guard] {
        return prepareProcess(id, source, *guard);
    }, [this, action](const std::optional<ProcessPreparation> &result) {
        const auto prepared = result.value_or(ProcessPreparation());
        if (prepared.result != ProcessActionResult::Ready)
            finishAction(prepared.result);
        // Without a row on screen nothing but the question says which one it is (#764).
        else if (action == Action::AskToQuit && prepared.critical == DesktopCritical::None && shown(m_action->identity))
            deliverAction(prepared.target, action);
        else
            confirmAction(prepared.target, prepared.critical);
    });
}

void ProcessPage::confirmAction(std::shared_ptr<const PreparedProcess> target, DesktopCritical critical)
{
    const auto title = m_action->action == Action::AskToQuit ? tr("Ask to Quit") : tr("End Process");
    auto *confirm = new QMessageBox(QMessageBox::Warning, title, QString(), QMessageBox::Cancel, this);
    confirm->setObjectName(u"processConfirmation"_s);
    // KDE's native dialog loses the Cancel default and focuses the other button (#625).
    confirm->setOption(QMessageBox::Option::DontUseNativeDialog);
    confirm->setAttribute(Qt::WA_DeleteOnClose);
    confirm->setTextFormat(Qt::PlainText);
    const auto question = m_action->action == Action::AskToQuit ? tr("Ask %1 (PID %2) to quit?")
                                                               : tr("End %1 (PID %2)?");
    confirm->setText(question.arg(m_action->name, QString::number(m_action->identity.pid)));
    confirm->setInformativeText(critical == DesktopCritical::None
        ? m_action->action == Action::AskToQuit ? tr("Unsaved work may be lost.")
                                                : tr("The process will be forced to quit. Unsaved work may be lost.")
        : tr("This will end or break your desktop session. Unsaved work in every app may be lost."));
    auto *button = confirm->addButton(title, QMessageBox::DestructiveRole);
    confirm->setDefaultButton(QMessageBox::Cancel);
    m_action->dialog = confirm;
    connect(confirm, &QDialog::finished, this, [this, confirm, button, target = std::move(target), critical] {
        m_action->dialog = nullptr;
        if (confirm->clickedButton() == button && !m_action->guard->cancelled())
            deliverAction(target, m_action->action, critical != DesktopCritical::None);
        else
            finishAction();
    });
    confirm->open();
}

void ProcessPage::deliverAction(std::shared_ptr<const PreparedProcess> prepared, Action action, bool warned)
{
    runStep([prepared, guard = m_action->guard, action, warned] {
        return actOnProcess(*prepared, action == Action::AskToQuit ? SIGTERM : SIGKILL, *guard, warned);
    }, [this, prepared, action](std::optional<ProcessActionResult> late) {
        const auto result = late.value_or(ProcessActionResult::Unverified);
        if (result == ProcessActionResult::AskAgain) {
            confirmAction(prepared, DesktopCritical::Unknown);
            return;
        }
        const bool quit = result == ProcessActionResult::Ready
            && action == Action::AskToQuit && m_action->identity.pid == uint(getpid());
        finishAction(result);
        if (quit && m_quit)
            m_quit();
    });
}

void ProcessPage::showCommandLine(QString text)
{
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName(u"processCommandLine"_s);
    dialog->setWindowTitle(tr("Command Line"));
    auto *layout = new QVBoxLayout(dialog);
    auto *command = new QPlainTextEdit(dialog);
    command->setAccessibleName(tr("Command Line"));
    command->setReadOnly(true);
    command->setUndoRedoEnabled(false);
    command->setPlainText(text);
    layout->addWidget(command);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    m_action->dialog = dialog;
    connect(dialog, &QDialog::finished, this, [this, command] {
        command->clear();
        m_action->dialog = nullptr;
        finishAction();
    });
    dialog->resize(440, 164);
    dialog->open();
}

void ProcessPage::finishAction(ProcessActionResult result)
{
    const auto action = m_action->action;
    // The signal can have gone out in the very last moment of a step that took too long.
    if (result == ProcessActionResult::Unverified && m_action->guard->sent().ended)
        result = ProcessActionResult::Ready;
    m_action.reset();
    if (result == ProcessActionResult::Cancelled)
        return;
    if (result == ProcessActionResult::Exited || (result == ProcessActionResult::Ready && action != Action::CommandLine))
        Q_EMIT actionRefreshRequested();
    if (result != ProcessActionResult::Unverified && result != ProcessActionResult::SendFailed)
        return;
    const auto title = action == Action::CommandLine ? tr("Show Command Line")
        : action == Action::AskToQuit ? tr("Ask to Quit") : tr("End Process");
    const auto text = action == Action::CommandLine ? tr("The command line is unavailable.")
        : result == ProcessActionResult::SendFailed ? tr("The signal could not be sent to the process.")
        : tr("The process could not be verified. Refresh the list or try again.");
    auto *message = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, this);
    message->setObjectName(u"processActionError"_s);
    message->setAttribute(Qt::WA_DeleteOnClose);
    message->open();
}

void ProcessPage::validateActionTarget(bool byUser)
{
    if (!m_action)
        return;
    // An update only ends the action if the process is gone or another one now. A
    // filter can hide its row just because app names can't be shown (#751).
    const int found = m_model->find(m_action->identity);
    const auto *row = byUser ? selectedRow() : found >= 0 ? &m_model->entry(found).row : nullptr;
    if (!row || row->identity != m_action->identity || terminalProcess(row->state) != m_action->wasTerminal)
        cancelAction();
}

void ProcessPage::cancelAction()
{
    if (!m_action)
        return;
    m_action->guard->cancel();
    if (m_action->menu)
        m_action->menu->hide();
    m_action->job.reset(); // It may be stuck. Nobody waits for it.
    if (m_action->dialog)
        m_action->dialog->reject();
    else
        finishAction();
}

void ProcessPage::hideEvent(QHideEvent *event)
{
    cancelAction();
    QWidget::hideEvent(event);
}

void ProcessPage::applySample(const QList<ProcessRow> &rows)
{
    const QScopedValueRollback guard(m_restoring, true);
    m_model->setIconScale(devicePixelRatioF()); // The first one can differ from that of a new page.
    m_model->apply(rows, m_proxy->sortColumn());
    restoreSelection();
    validateActionTarget(false);
    nameMenu();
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

bool ProcessPage::event(QEvent *event)
{
    if (event->type() == QEvent::DevicePixelRatioChange)
        m_model->setIconScale(devicePixelRatioF());
    return QWidget::event(event);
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
    QStyleOptionHeader option;
    option.initFrom(header);
    option.state |= QStyle::State_Horizontal;
    option.orientation = Qt::Horizontal;
    // Qt draws the headings bold while a row is selected.
    auto font = header->font();
    font.setBold(true);
    option.fontMetrics = QFontMetrics(font);
    for (int col = 0; col < ColumnCount; ++col) {
        option.section = col;
        option.text = m_model->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
        m_headerWidths[col] = header->style()->sizeFromContents(QStyle::CT_HeaderSection, &option, {}, header).width();
        m_sortedWidths[col] = std::max(m_headerWidths[col], header->sectionSizeHint(col));
        m_shortWidths[col] = m_headerWidths[col] - std::max(0, option.fontMetrics.horizontalAdvance(option.text)
                                                                   - option.fontMetrics.horizontalAdvance(option.text.left(2) + u'…'));
    }
    m_cellPadding = 2 * header->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
    // Not averageCharWidth(), which some fonts give far too large.
    // The icon and the margins around both are the delegate's.
    const int margin = m_table->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, m_table) + 1;
    m_nameWidth = fontMetrics().horizontalAdvance(QString(10, u'n')) + m_table->iconSize().width() + 4 * margin;
    m_numericWidths = m_model->numericWidths();
}

void ProcessPage::fitColumns(bool resizing)
{
    if (m_fitting)
        return;
    const QScopedValueRollback guard(m_fitting, true);
    auto *header = m_table->horizontalHeader();
    constexpr std::array minimum{0, 46, 0, 49, 74, 54, 0};
    const int available = m_table->viewport()->width();
    // A number is never cut off, only a heading.
    std::array<int, ColumnCount> contents{};
    for (const int col : numericColumns)
        contents[col] = std::max(minimum[col], m_numericWidths[col] + m_cellPadding);
    const auto fits = [&](const std::array<int, ColumnCount> &headings) {
        int sum = 0;
        for (int col = 0; col < ColumnCount; ++col)
            sum += std::max(headings[col], contents[col]);
        return sum <= available;
    };
    // With room for an arrow in every heading, the columns stay in place when the
    // sorting changes. In a tight window only the sorted one gets it. The names
    // of the processes need some room as well, more than a whole heading.
    contents[Name] = m_nameWidth;
    auto headings = m_sortedWidths;
    bool whole = fits(headings);
    if (!whole) {
        headings = m_headerWidths;
        const int sorted = header->sortIndicatorSection();
        if (sorted >= 0 && sorted < ColumnCount)
            headings[sorted] = m_sortedWidths[sorted];
        whole = fits(headings);
    }
    // The shortest that a heading gets, with its arrow.
    const auto least = [&](int col) { return m_shortWidths[col] + headings[col] - m_headerWidths[col]; };
    auto widths = contents;
    int remaining = available;
    for (const int col : numericColumns) {
        // Long translations may not push the other columns aside.
        widths[col] = std::max(contents[col], whole ? headings[col] : std::min(headings[col], available / 6));
        remaining -= widths[col];
    }
    const int status = headings[Status], application = headings[Application];
    if (whole) {
        // In a narrow window a share can be too small for its heading.
        const int name = std::max(headings[Name], contents[Name]);
        widths[Status] = std::clamp(remaining / 4, status, remaining - name - application);
        widths[Application] = std::clamp(remaining / 3, application, remaining - name - widths[Status]);
    } else {
        // Headings give way by what is missing, first the two next to the names.
        for (const int col : numericColumns) {
            const int missing = contents[Name] + least(Status) + least(Application) - remaining;
            const int given = std::clamp(missing, 0, std::max(0, widths[col] - std::max(contents[col], least(col))));
            widths[col] -= given;
            remaining += given;
        }
        remaining = std::max(0, remaining);
        const int shortest = least(Status) + least(Application);
        // The names come right after the shortest headings, but never get less than
        // a third, and also what the others don't need.
        const int rest = std::min({remaining * 2 / 3, status + application, std::max(shortest, remaining - contents[Name])});
        widths[Status] = rest < shortest ? rest * least(Status) / shortest
                                         : std::clamp(rest * status / (status + application), least(Status), rest - least(Application));
        widths[Application] = rest - widths[Status];
    }
    widths[Name] = remaining - widths[Status] - widths[Application];
    QSignalBlocker blocker(header);
    if (!resizing)
        blocker.unblock();
    for (int col = 0; col < ColumnCount; ++col) {
        const int needed = col == header->sortIndicatorSection() ? m_sortedWidths[col] : m_headerWidths[col];
        m_model->setShortened(col, widths[col] < needed);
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
