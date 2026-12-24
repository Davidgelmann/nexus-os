#include "historymodel.h"

#include <QLocale>
#include <QtConcurrentRun>

#include <algorithm>

using namespace Qt::StringLiterals;

HistoryModel::HistoryModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(&m_watcher, &QFutureWatcher<HistoryResult>::finished, this, [this] {
        const QFuture<HistoryResult> future = m_watcher.future();
        if (future.isCanceled() || future.resultCount() == 0) {
            return;
        }
        beginResetModel();
        m_result = future.result();
        applyFilter();
        endResetModel();
        Q_EMIT loadingChanged();
        Q_EMIT countChanged();
    });
}

HistoryModel::~HistoryModel()
{
    // The worker only holds copies, so there is no need to wait for it.
    m_watcher.disconnect();
    m_watcher.cancel();
}

void HistoryModel::setDirectory(const QString &directory)
{
    if (m_directory == directory) {
        return;
    }
    m_directory = directory;
    Q_EMIT directoryChanged();
    reload();
}

void HistoryModel::reload()
{
    if (m_directory.isEmpty()) {
        return;
    }
    m_watcher.cancel();
    m_watcher.setFuture(QtConcurrent::run(
        [](QPromise<HistoryResult> &promise, const QString &directory) {
            promise.addResult(readAptHistory(directory, [&promise] { return promise.isCanceled(); }));
        },
        m_directory));
    Q_EMIT loadingChanged();
}

bool HistoryModel::matches(const PackageChange &change) const
{
    return m_filter.isEmpty() || change.name.contains(m_filter, Qt::CaseInsensitive);
}

void HistoryModel::setFilter(const QString &filter)
{
    const QString text = filter.trimmed();
    if (m_filter == text) {
        return;
    }
    beginResetModel();
    m_filter = text;
    applyFilter();
    endResetModel();
    Q_EMIT filterChanged();
    Q_EMIT countChanged();
}

void HistoryModel::applyFilter()
{
    m_visible.clear();
    for (qsizetype i = 0; i < m_result.entries.size(); ++i) {
        const QList<PackageChange> &changes = m_result.entries.at(i).changes;
        if (m_filter.isEmpty() ||
            std::ranges::any_of(changes, [this](const PackageChange &change) { return matches(change); })) {
            m_visible.append(i);
        }
    }
}

int HistoryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> HistoryModel::roleNames() const
{
    return {{DayRole, "day"},        {TimeRole, "time"},           {CommandRole, "command"},
            {ErrorRole, "error"},    {CompletedRole, "completed"}, {CountsRole, "counts"},
            {ChangesRole, "changes"}};
}

QVariant HistoryModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }
    const HistoryEntry &entry = m_result.entries.at(m_visible.at(index.row()));
    switch (role) {
    case DayRole:
        return entry.start.date().toString(Qt::ISODate);
    case TimeRole:
        return QLocale().toString(entry.start.time(), QLocale::ShortFormat);
    case CommandRole:
        return entry.command;
    case ErrorRole:
        return entry.error;
    case CompletedRole:
        return entry.completed;
    case CountsRole: {
        const auto number = [&](PackageChange::Action action) {
            return static_cast<int>(std::ranges::count(entry.changes, action, &PackageChange::action));
        };
        return QVariantMap{
            {u"installed"_s, number(PackageChange::Installed)},
            {u"updated"_s, number(PackageChange::Updated)},
            {u"removed"_s, number(PackageChange::Removed)},
            {u"other"_s, number(PackageChange::Downgraded) + number(PackageChange::Reinstalled)},
        };
    }
    case ChangesRole: {
        QVariantList changes;
        for (const PackageChange &change : entry.changes) {
            if (!matches(change)) {
                continue;
            }
            const QString action = change.action == PackageChange::Installed     ? u"installed"_s
                                   : change.action == PackageChange::Updated     ? u"updated"_s
                                   : change.action == PackageChange::Downgraded  ? u"downgraded"_s
                                   : change.action == PackageChange::Reinstalled ? u"reinstalled"_s
                                                                                 : u"removed"_s;
            changes.append(QVariantMap{{u"action"_s, action},
                                       {u"name"_s, change.name},
                                       {u"oldVersion"_s, change.oldVersion},
                                       {u"newVersion"_s, change.newVersion}});
        }
        return changes;
    }
    default:
        return {};
    }
}
