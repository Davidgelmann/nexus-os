#include "keyedlistmodel.h"

#include <algorithm>

void KeyedListModel::setKey(const QString &key)
{
    if (m_key == key) {
        return;
    }
    beginResetModel();
    m_key = key;
    m_rows = withoutDuplicates(m_rows);
    endResetModel();
    Q_EMIT keyChanged();
    Q_EMIT rowsChanged();
}

void KeyedListModel::setRows(const QVariantList &rows)
{
    if (m_rows == rows) {
        return;
    }
    if (m_key.isEmpty()) {
        // The key is set later in the same QML object.
        beginResetModel();
        m_rows = rows;
        endResetModel();
        Q_EMIT rowsChanged();
        return;
    }

    const QVariantList wanted = withoutDuplicates(rows);
    removeMissing(wanted);
    for (int row = 0; row < wanted.size(); ++row) {
        const QVariant &entry = wanted.at(row);
        const QVariant wantedKey = keyOf(entry);
        const auto found = std::find_if(m_rows.cbegin() + row, m_rows.cend(),
                                        [&](const QVariant &candidate) { return keyOf(candidate) == wantedKey; });
        if (found == m_rows.cend()) {
            beginInsertRows({}, row, row);
            m_rows.insert(row, entry);
            endInsertRows();
            continue;
        }
        const int from = static_cast<int>(found - m_rows.cbegin());
        if (from != row) {
            beginMoveRows({}, from, from, {}, row);
            m_rows.move(from, row);
            endMoveRows();
        }
        if (m_rows.at(row) != entry) {
            m_rows[row] = entry;
            Q_EMIT dataChanged(index(row), index(row), {EntryRole});
        }
    }
    Q_EMIT rowsChanged();
}

int KeyedListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant KeyedListModel::data(const QModelIndex &index, int role) const
{
    return checkIndex(index, CheckIndexOption::IndexIsValid) && role == EntryRole ? m_rows.at(index.row()) : QVariant();
}

QHash<int, QByteArray> KeyedListModel::roleNames() const
{
    return {{EntryRole, "entry"}};
}

QVariantList KeyedListModel::withoutDuplicates(const QVariantList &rows) const
{
    QVariantList seen;
    QVariantList result;
    for (const QVariant &row : rows) {
        const QVariant key = keyOf(row);
        if (!seen.contains(key)) {
            seen.append(key);
            result.append(row);
        }
    }
    return result;
}

void KeyedListModel::removeMissing(const QVariantList &wanted)
{
    QVariantList keys;
    keys.reserve(wanted.size());
    for (const QVariant &row : wanted) {
        keys.append(keyOf(row));
    }
    for (int row = count() - 1; row >= 0; --row) {
        if (!keys.contains(keyOf(m_rows.at(row)))) {
            beginRemoveRows({}, row, row);
            m_rows.removeAt(row);
            endRemoveRows();
        }
    }
}
