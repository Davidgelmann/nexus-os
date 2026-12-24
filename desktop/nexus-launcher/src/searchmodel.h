#pragma once

#include "appcatalog.h"

#include <QAbstractListModel>
#include <QPointer>

/// Results for what the user types: a calculation, applications, settings
/// pages and, always last, a web search.
class SearchModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(AppCatalog *catalog READ catalog WRITE setCatalog NOTIFY catalogChanged REQUIRED)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /// The row that Return opens, or -1. Never the web search, so that a
    /// mistyped name is not sent anywhere.
    Q_PROPERTY(int bestRow READ bestRow NOTIFY countChanged)

public:
    enum Kind {
        Application,
        Calculation,
        Setting,
        WebSearch,
    };
    Q_ENUM(Kind)

    enum Role {
        KindRole = Qt::UserRole + 1,
        /// Desktop file ID, result of the calculation, settings page or text
        /// for the web search.
        TargetRole,
        TitleRole,
        SubtitleRole,
        IconRole,
    };

    using QAbstractListModel::QAbstractListModel;

    [[nodiscard]] AppCatalog *catalog() const { return m_catalog; }
    void setCatalog(AppCatalog *catalog);
    [[nodiscard]] QString query() const { return m_query; }
    void setQuery(const QString &query);
    [[nodiscard]] int count() const { return int(m_results.size()); }
    [[nodiscard]] int bestRow() const;

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// { kind, target, title } of a row, or an empty object.
    Q_INVOKABLE [[nodiscard]] QVariantMap get(int row) const;

Q_SIGNALS:
    void catalogChanged();
    void queryChanged();
    void countChanged();

private:
    struct Result {
        Kind kind = Application;
        QString target;
        QString title;
        QString subtitle;
        QString icon;

        [[nodiscard]] bool sameItem(const Result &other) const;
        bool operator==(const Result &) const = default;
    };

    void reload();
    [[nodiscard]] QList<Result> search() const;
    void apply(const QList<Result> &results);

    QPointer<AppCatalog> m_catalog;
    QString m_query;
    QList<Result> m_results;
};
