#include "processmodel.h"

#include "processrole.h"

#include <QSet>
#include <QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

/// The list shows one decimal of a percentage. Sorting by the same number keeps
/// rows from trading places without a visible reason.
int shownProcessor(double share)
{
    constexpr double steps = 1000;
    return static_cast<int>(std::lround(share * steps));
}

int compare(const Process &left, const Process &right, ProcessModel::Column column)
{
    switch (column) {
    case ProcessModel::Name:
        return QString::compare(left.name, right.name, Qt::CaseInsensitive);
    case ProcessModel::User:
        return QString::compare(left.user, right.user, Qt::CaseInsensitive);
    case ProcessModel::Processor:
        return shownProcessor(left.processor) - shownProcessor(right.processor);
    case ProcessModel::Memory:
        return left.memory < right.memory ? -1 : left.memory > right.memory ? 1 : 0;
    }
    return 0;
}

} // namespace

ProcessModel::ProcessModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_timer.setInterval(std::chrono::seconds(2));
    connect(&m_timer, &QTimer::timeout, this, &ProcessModel::refresh);
    connect(&m_watcher, &QFutureWatcher<ProcessList>::finished, this, [this] { setProcesses(m_watcher.result()); });
}

int ProcessModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> ProcessModel::roleNames() const
{
    return {{PidRole, "pid"}, {NameRole, "name"},           {UserRole, "user"},
            {OwnRole, "own"}, {ProcessorRole, "processor"}, {MemoryRole, "memory"}};
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Process &process = m_rows[index.row()];
    switch (role) {
    case PidRole:
        return process.key.pid;
    case Qt::DisplayRole:
    case NameRole:
        return process.name;
    case UserRole:
        return process.user;
    case OwnRole:
        return process.own;
    case ProcessorRole:
        return process.processor;
    case MemoryRole:
        return static_cast<double>(process.memory);
    default:
        return {};
    }
}

void ProcessModel::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    if (active) {
        m_timer.start();
        refresh();
    } else {
        m_timer.stop();
    }
    Q_EMIT activeChanged();
}

void ProcessModel::refresh()
{
    if (!m_watcher.isRunning()) {
        m_watcher.setFuture(QtConcurrent::run([proc = m_proc, before = m_all] {
            ProcessList list = readProcesses(proc);
            compareProcesses(before, list);
            return list;
        }));
    }
}

void ProcessModel::setProcesses(const ProcessList &list)
{
    m_all = list;
    m_ready = true;
    arrange();
}

void ProcessModel::setSearch(const QString &search)
{
    if (m_search != search) {
        m_search = search;
        Q_EMIT filterChanged();
        arrange();
    }
}

void ProcessModel::setOwnOnly(bool ownOnly)
{
    if (m_ownOnly != ownOnly) {
        m_ownOnly = ownOnly;
        Q_EMIT filterChanged();
        arrange();
    }
}

void ProcessModel::sortBy(Column column)
{
    // Large numbers and the start of the alphabet are what people look for.
    m_descending = m_column == column ? !m_descending : column == Processor || column == Memory;
    m_column = column;
    Q_EMIT sortChanged();
    arrange();
}

bool ProcessModel::isShown(const Process &process) const
{
    if (m_ownOnly && !process.own) {
        return false;
    }
    const QString text = m_search.trimmed();
    return text.isEmpty() || process.name.contains(text, Qt::CaseInsensitive) ||
           process.user.contains(text, Qt::CaseInsensitive) || QString::number(process.key.pid) == text;
}

bool ProcessModel::isBefore(const Process &left, const Process &right) const
{
    const int order = compare(left, right, m_column);
    if (order != 0) {
        return m_descending ? order > 0 : order < 0;
    }
    const int names = compare(left, right, Name);
    return names != 0 ? names < 0 : left.key < right.key;
}

void ProcessModel::arrange()
{
    QList<Process> wanted;
    for (const Process &process : std::as_const(m_all.processes)) {
        if (isShown(process)) {
            wanted.append(process);
        }
    }
    std::ranges::sort(wanted, [this](const Process &left, const Process &right) { return isBefore(left, right); });
    QMap<ProcessKey, qsizetype> places;
    for (qsizetype i = 0; i < wanted.size(); ++i) {
        places.insert(wanted[i].key, i);
    }

    for (int row = count() - 1; row >= 0; --row) {
        if (!places.contains(m_rows[row].key)) {
            beginRemoveRows({}, row, row);
            m_rows.removeAt(row);
            endRemoveRows();
        }
    }
    QSet<int> known;
    for (const Process &process : std::as_const(m_rows)) {
        known.insert(process.key.pid);
    }
    for (int row = 0; row < wanted.size(); ++row) {
        const Process &process = wanted[row];
        if (!known.contains(process.key.pid)) {
            beginInsertRows({}, row, row);
            m_rows.insert(row, process);
            endInsertRows();
            continue;
        }
        // Rows before this one are in place, so it can only be further down.
        int from = row;
        while (m_rows[from].key != process.key) {
            ++from;
        }
        if (from != row) {
            beginMoveRows({}, from, from, {}, row);
            m_rows.move(from, row);
            endMoveRows();
        }
        m_rows[row] = process;
    }
    if (!m_rows.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(count() - 1));
    }
    if (m_selected.pid != 0 && selectedRow() < 0) {
        m_selected = {};
    }
    Q_EMIT selectionChanged();
    Q_EMIT refreshed();
}

int ProcessModel::selectedRow() const
{
    const auto found = std::ranges::find(m_rows, m_selected, &Process::key);
    return found == m_rows.cend() ? -1 : static_cast<int>(found - m_rows.cbegin());
}

QVariantMap ProcessModel::selected() const
{
    const int row = selectedRow();
    if (row < 0) {
        return {};
    }
    const Process &process = m_rows[row];
    return {{u"pid"_s, process.key.pid},
            {u"startTime"_s, process.key.startTime},
            {u"name"_s, process.name},
            {u"own"_s, process.own},
            {u"role"_s, int(ProcessRole::of(process.name))},
            {u"itself"_s, process.key.pid == getpid()}};
}

void ProcessModel::select(int row)
{
    m_selected = row >= 0 && row < count() ? m_rows[row].key : ProcessKey{};
    Q_EMIT selectionChanged();
}
