#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QStringList>

class Store;

/// Applications of the store in a given order, for the grids.
class ApplicationModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Store")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        NameRole,
        SummaryRole,
        IconRole,
        SourcesRole,
        InstalledRole,
        BusyRole,
        FractionRole,
        ReleasedRole,
    };

    explicit ApplicationModel(const Store *store, QObject *parent = nullptr);

    [[nodiscard]] QStringList keys() const { return m_keys; }
    Q_INVOKABLE [[nodiscard]] QString keyAt(int row) const { return m_keys.value(row); }
    /// Keys that the store does not have are left out.
    void setKeys(const QStringList &keys);
    /// The data of one application, or of all if `key` is empty, is different.
    void refresh(const QString &key = {});

    [[nodiscard]] int count() const { return int(m_keys.size()); }
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void countChanged();

private:
    const Store *m_store;
    QStringList m_keys;
};
