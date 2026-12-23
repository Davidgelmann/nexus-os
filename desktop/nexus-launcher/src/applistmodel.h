#pragma once

#include "appcatalog.h"

#include <QAbstractListModel>
#include <QPointer>

/// Applications of the catalogue for a grid: one main category, all of them by
/// name, or the most used ones.
class AppListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(AppCatalog *catalog READ catalog WRITE setCatalog NOTIFY catalogChanged REQUIRED)
    /// Empty shows all.
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    /// Shows this many applications, the most used first, and only used ones.
    /// 0 turns this off.
    Q_PROPERTY(int mostUsed READ mostUsed WRITE setMostUsed NOTIFY mostUsedChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        AppIdRole = Qt::UserRole + 1,
        NameRole,
        GenericNameRole,
        CommentRole,
        IconRole,
        KeywordsRole,
        CategoriesRole,
        ActionsRole,
        PinnedRole,
    };

    using QAbstractListModel::QAbstractListModel;

    [[nodiscard]] AppCatalog *catalog() const { return m_catalog; }
    void setCatalog(AppCatalog *catalog);
    [[nodiscard]] QString category() const { return m_category; }
    void setCategory(const QString &category);
    [[nodiscard]] int mostUsed() const { return m_mostUsed; }
    void setMostUsed(int count);
    [[nodiscard]] int count() const { return int(m_apps.size()); }

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE [[nodiscard]] QString appIdAt(int row) const;

Q_SIGNALS:
    void catalogChanged();
    void categoryChanged();
    void mostUsedChanged();
    void countChanged();

private:
    void reload();

    QPointer<AppCatalog> m_catalog;
    QString m_category;
    int m_mostUsed = 0;
    QList<AppEntry> m_apps;
};
