#pragma once

#include "statusnotifieritem.h"
#include "statusnotifierwatcher.h"

#include <QAbstractListModel>
#include <QDBusServiceWatcher>
#include <QList>
#include <QQmlEngine>

/// The tray items that want to be seen, in the order of their registration.
/// This is a StatusNotifierHost for whichever process owns the registry.
class TrayModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        ItemRole = Qt::UserRole + 1
    };

    explicit TrayModel(QObject *parent = nullptr);

    [[nodiscard]] int count() const { return int(m_visible.size()); }
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override { return {{ItemRole, "item"}}; }

Q_SIGNALS:
    void countChanged();

private Q_SLOTS:
    void add(const QString &address);
    void remove(const QString &address);

private:
    void connectToRegistry();
    void clear();
    void updateVisibility(StatusNotifierItem *item);
    void hide(StatusNotifierItem *item);

    StatusNotifierWatcher m_registry;
    QDBusServiceWatcher m_registryOwner;
    QString m_hostName;
    // All items in order, and those that are rows of this model.
    QList<StatusNotifierItem *> m_items;
    QList<StatusNotifierItem *> m_visible;
};
