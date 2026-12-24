#include "applicationmodel.h"

#include "store.h"

#include <QLocale>

ApplicationModel::ApplicationModel(const Store *store, QObject *parent)
    : QAbstractListModel(parent)
    , m_store(store)
{
}

void ApplicationModel::setKeys(const QStringList &keys)
{
    QStringList known;
    known.reserve(keys.size());
    for (const QString &key : keys) {
        if (m_store->entry(key) != nullptr) {
            known.append(key);
        }
    }
    if (known == m_keys) {
        refresh();
        return;
    }
    const bool sizeChanges = known.size() != m_keys.size();
    beginResetModel();
    m_keys = known;
    endResetModel();
    if (sizeChanges) {
        Q_EMIT countChanged();
    }
}

void ApplicationModel::refresh(const QString &key)
{
    if (m_keys.isEmpty()) {
        return;
    }
    if (key.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(count() - 1));
    } else if (const qsizetype row = m_keys.indexOf(key); row >= 0) {
        Q_EMIT dataChanged(index(int(row)), index(int(row)));
    }
}

int ApplicationModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant ApplicationModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const QString &key = m_keys.at(index.row());
    const Entry *entry = m_store->entry(key);
    if (entry == nullptr) {
        return {};
    }
    const JobQueue::Job *job = m_store->jobs()->activeJob(key);
    switch (role) {
    case KeyRole:
        return key;
    case Qt::DisplayRole:
    case NameRole:
        return entry->name;
    case SummaryRole:
        return entry->summary;
    case IconRole:
        return entry->icon;
    case SourcesRole:
        return m_store->sourceText(*entry);
    case InstalledRole:
        return !m_store->installedSources(key).isEmpty();
    case BusyRole:
        return job != nullptr;
    case FractionRole:
        return job != nullptr ? job->fraction : -1;
    case ReleasedRole:
        return entry->released.isValid() ? QLocale().toString(entry->released.date(), QLocale::ShortFormat)
                                         : QString();
    default:
        return {};
    }
}

QHash<int, QByteArray> ApplicationModel::roleNames() const
{
    return {{KeyRole, "key"},         {NameRole, "name"},           {SummaryRole, "summary"},
            {IconRole, "iconName"},   {SourcesRole, "sources"},     {InstalledRole, "installed"},
            {BusyRole, "busy"},       {FractionRole, "fraction"},   {ReleasedRole, "released"}};
}
