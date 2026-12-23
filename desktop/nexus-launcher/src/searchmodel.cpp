#include "searchmodel.h"

#include "calculator.h"

#include <QLocale>

#include <algorithm>

using namespace Qt::StringLiterals;
using nexus::SearchQuery;

namespace
{

constexpr qsizetype MaximumApplications = 12;
constexpr qsizetype MaximumSettings = 4;

/// The best matches of `items`. Typos only count when no name fits, so that
/// they do not add noise to a good result.
template <typename Item, typename Usage>
QList<const Item *> bestMatches(const SearchQuery &query, const QList<Item> &items, qsizetype limit, Usage usage)
{
    struct Match {
        const Item *item = nullptr;
        SearchQuery::Rank rank = SearchQuery::None;
        double usage = 0;
    };
    QList<Match> matches;
    const auto collect = [&](bool allowTypos) {
        matches.clear();
        for (const Item &item : items) {
            const SearchQuery::Rank rank = query.rank(item.terms, allowTypos);
            if (rank != SearchQuery::None) {
                matches.append({&item, rank, usage(item)});
            }
        }
    };
    collect(false);
    const auto hasGoodName = [](const Match &match) { return match.rank >= SearchQuery::NamePart; };
    if (std::none_of(matches.cbegin(), matches.cend(), hasGoodName)) {
        collect(true);
    }
    // The items are sorted by name, which decides when nothing else does.
    std::stable_sort(matches.begin(), matches.end(), [](const Match &left, const Match &right) {
        if (left.rank != right.rank) {
            return left.rank > right.rank;
        }
        if (left.usage != right.usage) {
            return left.usage > right.usage;
        }
        return left.item->name.size() < right.item->name.size();
    });
    matches.resize(std::min(matches.size(), limit));
    QList<const Item *> result;
    for (const Match &match : std::as_const(matches)) {
        result.append(match.item);
    }
    return result;
}

} // namespace

bool SearchModel::Result::sameItem(const Result &other) const
{
    // The calculation and the web search change with every letter, but stay
    // the same row on the screen.
    return kind == other.kind && (kind == Calculation || kind == WebSearch || target == other.target);
}

void SearchModel::setCatalog(AppCatalog *catalog)
{
    if (m_catalog == catalog) {
        return;
    }
    if (m_catalog != nullptr) {
        disconnect(m_catalog, nullptr, this, nullptr);
    }
    m_catalog = catalog;
    if (m_catalog != nullptr) {
        connect(m_catalog, &AppCatalog::applicationsChanged, this, &SearchModel::reload);
    }
    Q_EMIT catalogChanged();
    reload();
}

void SearchModel::setQuery(const QString &query)
{
    if (m_query == query) {
        return;
    }
    m_query = query;
    reload();
    Q_EMIT queryChanged();
}

void SearchModel::reload()
{
    apply(search());
}

QList<SearchModel::Result> SearchModel::search() const
{
    QList<Result> results;
    const QString text = m_query.simplified();
    if (text.isEmpty() || m_catalog == nullptr) {
        return results;
    }

    const QString point = QLocale().decimalPoint();
    const QChar decimalPoint = point.isEmpty() ? u'.' : point.front();
    if (const std::optional<double> value = nexus::calculate(text, decimalPoint)) {
        const QString number = nexus::formatNumber(*value, decimalPoint);
        results.append({.kind = Calculation,
                        .target = number,
                        .title = number,
                        .subtitle = tr("Press Return to copy the result"),
                        .icon = u"accessories-calculator"_s});
    }

    const SearchQuery query(text);
    const AppCatalog &catalog = *m_catalog;
    const auto apps = bestMatches(query, catalog.applications(), MaximumApplications,
                                  [&catalog](const AppEntry &app) { return catalog.usage(app.id); });
    for (const AppEntry *app : apps) {
        const bool repeats = app->genericName.compare(app->name, Qt::CaseInsensitive) == 0;
        results.append({.kind = Application,
                        .target = app->id,
                        .title = app->name,
                        .subtitle = app->genericName.isEmpty() || repeats ? app->comment : app->genericName,
                        .icon = app->icon});
    }
    const auto modules =
        bestMatches(query, catalog.settingsModules(), MaximumSettings, [](const SettingsModule &) { return 0.0; });
    for (const SettingsModule *module : modules) {
        results.append({.kind = Setting,
                        .target = module->id,
                        .title = module->name,
                        .subtitle = module->comment,
                        .icon = module->icon});
    }
    results.append({.kind = WebSearch,
                    .target = text,
                    .title = tr("Search the web for \"%1\"").arg(text),
                    .subtitle = tr("Opens DuckDuckGo in your browser"),
                    .icon = u"internet-web-browser"_s});
    return results;
}

void SearchModel::apply(const QList<Result> &results)
{
    // Changes go row by row, so that the list can move what stays.
    for (qsizetype row = m_results.size() - 1; row >= 0; --row) {
        const auto same = [this, row](const Result &result) { return result.sameItem(m_results[row]); };
        if (std::none_of(results.cbegin(), results.cend(), same)) {
            beginRemoveRows({}, int(row), int(row));
            m_results.removeAt(row);
            endRemoveRows();
        }
    }
    for (qsizetype row = 0; row < results.size(); ++row) {
        qsizetype old = row;
        while (old < m_results.size() && !m_results[old].sameItem(results[row])) {
            ++old;
        }
        if (old == m_results.size()) {
            beginInsertRows({}, int(row), int(row));
            m_results.insert(row, results[row]);
            endInsertRows();
            continue;
        }
        if (old != row) {
            beginMoveRows({}, int(old), int(old), {}, int(row));
            m_results.move(old, row);
            endMoveRows();
        }
        if (m_results[row] != results[row]) {
            m_results[row] = results[row];
            Q_EMIT dataChanged(index(int(row)), index(int(row)));
        }
    }
    Q_EMIT countChanged();
}

int SearchModel::bestRow() const
{
    return m_results.isEmpty() || m_results.front().kind == WebSearch ? -1 : 0;
}

int SearchModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant SearchModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Result &result = m_results[index.row()];
    switch (role) {
    case KindRole:
        return result.kind;
    case TargetRole:
        return result.target;
    case Qt::DisplayRole:
    case TitleRole:
        return result.title;
    case SubtitleRole:
        return result.subtitle;
    case IconRole:
        return result.icon;
    default:
        return {};
    }
}

QHash<int, QByteArray> SearchModel::roleNames() const
{
    return {{KindRole, "kind"},
            {TargetRole, "target"},
            {TitleRole, "title"},
            {SubtitleRole, "subtitle"},
            {IconRole, "icon"}};
}

QVariantMap SearchModel::get(int row) const
{
    if (row < 0 || row >= count()) {
        return {};
    }
    const Result &result = m_results[row];
    return {{u"kind"_s, result.kind}, {u"target"_s, result.target}, {u"title"_s, result.title}};
}
