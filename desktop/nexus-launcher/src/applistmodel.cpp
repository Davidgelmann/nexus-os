#include "applistmodel.h"

#include <algorithm>

void AppListModel::setCatalog(AppCatalog *catalog)
{
    if (m_catalog == catalog) {
        return;
    }
    if (m_catalog != nullptr) {
        disconnect(m_catalog, nullptr, this, nullptr);
    }
    m_catalog = catalog;
    if (m_catalog != nullptr) {
        connect(m_catalog, &AppCatalog::applicationsChanged, this, &AppListModel::reload);
        connect(m_catalog, &AppCatalog::usageChanged, this, [this] {
            if (m_mostUsed > 0) {
                reload();
            }
        });
        connect(m_catalog, &AppCatalog::pinnedChanged, this, [this] {
            if (!m_apps.isEmpty()) {
                Q_EMIT dataChanged(index(0), index(count() - 1), {PinnedRole});
            }
        });
    }
    Q_EMIT catalogChanged();
    reload();
}

void AppListModel::setCategory(const QString &category)
{
    if (m_category == category) {
        return;
    }
    m_category = category;
    Q_EMIT categoryChanged();
    reload();
}

void AppListModel::setMostUsed(int count)
{
    const int valid = std::max(0, count);
    if (m_mostUsed == valid) {
        return;
    }
    m_mostUsed = valid;
    Q_EMIT mostUsedChanged();
    reload();
}

void AppListModel::reload()
{
    QList<AppEntry> apps;
    if (m_catalog != nullptr) {
        QList<std::pair<double, qsizetype>> order;
        const QList<AppEntry> &all = m_catalog->applications();
        for (qsizetype i = 0; i < all.size(); ++i) {
            const double usage = m_mostUsed > 0 ? m_catalog->usage(all[i].id) : 0;
            if ((m_category.isEmpty() || all[i].mainCategory == m_category) && (m_mostUsed == 0 || usage > 0)) {
                order.emplaceBack(usage, i);
            }
        }
        if (m_mostUsed > 0) {
            std::stable_sort(order.begin(), order.end(),
                             [](const auto &left, const auto &right) { return left.first > right.first; });
            order.resize(std::min<qsizetype>(order.size(), m_mostUsed));
        }
        apps.reserve(order.size());
        for (const auto &[usage, position] : std::as_const(order)) {
            apps.append(all[position]);
        }
    }
    const auto same = [](const AppEntry &left, const AppEntry &right) { return left.sameAs(right); };
    if (std::equal(apps.cbegin(), apps.cend(), m_apps.cbegin(), m_apps.cend(), same)) {
        return;
    }
    const bool countDiffers = apps.size() != m_apps.size();
    beginResetModel();
    m_apps = std::move(apps);
    endResetModel();
    if (countDiffers) {
        Q_EMIT countChanged();
    }
}

int AppListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant AppListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const AppEntry &app = m_apps[index.row()];
    switch (role) {
    case AppIdRole:
        return app.id;
    case Qt::DisplayRole:
    case NameRole:
        return app.name;
    case GenericNameRole:
        return app.genericName;
    case CommentRole:
        return app.comment;
    case IconRole:
        return app.icon;
    case KeywordsRole:
        return app.keywords;
    case CategoriesRole:
        return app.categories;
    case ActionsRole:
        return m_catalog != nullptr ? m_catalog->actions(app.id) : QVariantList();
    case PinnedRole:
        return m_catalog != nullptr && m_catalog->isPinned(app.id);
    default:
        return {};
    }
}

QHash<int, QByteArray> AppListModel::roleNames() const
{
    return {{AppIdRole, "appId"},           {NameRole, "name"},       {GenericNameRole, "genericName"},
            {CommentRole, "comment"},       {IconRole, "icon"},       {KeywordsRole, "keywords"},
            {CategoriesRole, "categories"}, {ActionsRole, "actions"}, {PinnedRole, "pinned"}};
}

QString AppListModel::appIdAt(int row) const
{
    return row >= 0 && row < count() ? m_apps[row].id : QString();
}
