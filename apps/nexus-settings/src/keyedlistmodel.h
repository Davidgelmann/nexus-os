#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QVariantList>

/// List model over the dictionaries of a service property. A new list changes
/// only the rows that differ, so controls keep their focus and their drag while
/// the service reports, for example, new signal strengths.
class KeyedListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    /// Dictionaries. Later ones with a key that was already there are ignored.
    Q_PROPERTY(QVariantList rows READ rows WRITE setRows NOTIFY rowsChanged)
    /// Dictionary entry that identifies a row.
    Q_PROPERTY(QString key READ key WRITE setKey NOTIFY keyChanged)
    Q_PROPERTY(int count READ count NOTIFY rowsChanged)

public:
    enum Role {
        EntryRole = Qt::UserRole + 1,
    };

    using QAbstractListModel::QAbstractListModel;

    [[nodiscard]] QVariantList rows() const { return m_rows; }
    void setRows(const QVariantList &rows);
    [[nodiscard]] QString key() const { return m_key; }
    void setKey(const QString &key);
    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void rowsChanged();
    void keyChanged();

private:
    [[nodiscard]] QVariant keyOf(const QVariant &row) const { return row.toMap().value(m_key); }
    [[nodiscard]] QVariantList withoutDuplicates(const QVariantList &rows) const;
    void removeMissing(const QVariantList &wanted);

    QString m_key;
    QVariantList m_rows;
};
