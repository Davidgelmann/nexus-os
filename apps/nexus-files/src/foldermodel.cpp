#include "foldermodel.h"

#include "filenames.h"

#include <QLocale>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

QString dateText(const QDateTime &time)
{
    return time.isValid() ? QLocale().toString(time.toLocalTime(), QLocale::ShortFormat) : QString();
}

template<typename T>
int compare(const T &left, const T &right)
{
    return left < right ? -1 : right < left ? 1 : 0;
}

} // namespace

FolderModel::FolderModel(QObject *parent)
    : QSortFilterProxyModel(parent)
    , m_source(new FolderSource(this))
{
    setSourceModel(m_source);
    setDynamicSortFilter(true);
    sort(0);
    m_settleTimer.setSingleShot(true);
    m_settleTimer.setInterval(0);
    connect(&m_settleTimer, &QTimer::timeout, this, &FolderModel::settle);

    connect(m_source, &FolderSource::loadingChanged, this, [this] {
        if (!loading()) {
            // What did not arrive with the folder will not come any more.
            applyPending();
            m_pending.clear();
        }
        Q_EMIT loadingChanged();
    });
    connect(m_source, &FolderSource::errorChanged, this, &FolderModel::errorChanged);
    connect(m_source, &FolderSource::renamed, this, [this](const QUrl &url) {
        m_url = url;
        Q_EMIT urlChanged();
        Q_EMIT renamed(url);
    });
    connect(this, &QAbstractItemModel::rowsInserted, this, &FolderModel::rowsChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &FolderModel::rowsChanged);
    connect(this, &QAbstractItemModel::rowsMoved, this, &FolderModel::rowsChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &FolderModel::rowsChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &FolderModel::rowsChanged);
    connect(this, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex & /*first*/, const QModelIndex & /*last*/, const QList<int> &roles) {
                if (roles.isEmpty()) {
                    m_settleTimer.start();
                }
            });
}

void FolderModel::setUrl(const QUrl &url)
{
    const QUrl clean = filenames::cleaned(url);
    if (m_url == clean) {
        return;
    }
    m_url = clean;
    m_pending.clear();
    m_current = QModelIndex();
    m_anchor = QModelIndex();
    m_lastCurrentRow = -1;
    m_source->open(clean);
    Q_EMIT urlChanged();
    rowsChanged();
}

void FolderModel::setShowHidden(bool show)
{
    if (m_showHidden != show) {
        m_showHidden = show;
        m_source->setShowHidden(show);
        Q_EMIT showHiddenChanged();
    }
}

void FolderModel::setFilter(const QString &filter)
{
    if (m_filter == filter) {
        return;
    }
    beginFilterChange();
    m_filter = filter;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
    deselectHidden();
    Q_EMIT filterChanged();
}

void FolderModel::setSortKey(SortKey key)
{
    if (m_sortKey != key) {
        m_sortKey = key;
        sortAgain();
    }
}

void FolderModel::setDescending(bool descending)
{
    if (m_descending != descending) {
        m_descending = descending;
        sortAgain();
    }
}

void FolderModel::sortAgain()
{
    // sort() does nothing when the column and order stay the same.
    setDynamicSortFilter(false);
    sort(-1);
    sort(0);
    setDynamicSortFilter(true);
    Q_EMIT sortChanged();
}

void FolderModel::setCutUrls(const QList<QUrl> &urls)
{
    if (m_cutUrls == urls) {
        return;
    }
    m_cutUrls = urls;
    m_cutSet = QSet<QUrl>(urls.cbegin(), urls.cend());
    if (count() > 0) {
        Q_EMIT dataChanged(index(0, 0), index(count() - 1, 0), {CutRole});
    }
    Q_EMIT cutUrlsChanged();
}

const FolderSource::Entry *FolderModel::entryAt(int row) const
{
    return isValidRow(row) ? &m_source->entry(mapToSource(index(row, 0)).row()) : nullptr;
}

bool FolderModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const FolderSource::Entry &one = m_source->entry(left.row());
    const FolderSource::Entry &two = m_source->entry(right.row());
    if (one.item.isDir() != two.item.isDir()) {
        return one.item.isDir();
    }
    int order = 0;
    switch (m_sortKey) {
    case SortKey::Name:
        break;
    case SortKey::Size:
        // The size of a folder's own entry says nothing about its content.
        order = one.item.isDir() ? 0 : compare(one.item.size(), two.item.size());
        break;
    case SortKey::Date:
        order = compare(one.item.time(KFileItem::ModificationTime), two.item.time(KFileItem::ModificationTime));
        break;
    case SortKey::Type:
        order = one.typeText.localeAwareCompare(two.typeText);
        break;
    }
    if (order != 0) {
        return m_descending ? order > 0 : order < 0;
    }
    order = one.sortKey.compare(two.sortKey);
    if (order == 0) {
        order = one.item.url().path().compare(two.item.url().path());
    }
    return m_descending && m_sortKey == SortKey::Name ? order > 0 : order < 0;
}

bool FolderModel::filterAcceptsRow(int sourceRow, const QModelIndex & /*sourceParent*/) const
{
    return m_filter.isEmpty() || m_source->entry(sourceRow).name.contains(m_filter, Qt::CaseInsensitive);
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    const FolderSource::Entry *entry = entryAt(index.row());
    if (entry == nullptr) {
        return {};
    }
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return entry->name;
    case UrlRole:
        return entry->item.url();
    case IconRole:
        return entry->iconName;
    case TypeRole:
        return entry->typeText;
    case SizeRole:
        return entry->item.isDir() ? QString() : filenames::sizeText(entry->item.size());
    case ModifiedRole:
        return dateText(entry->item.time(KFileItem::ModificationTime));
    case FolderRole:
        return entry->item.isDir();
    case LinkRole:
        return entry->item.isLink();
    case HiddenRole:
        return entry->item.isHidden();
    case PictureRole:
        return !entry->item.isDir() && entry->item.currentMimeType().name().startsWith("image/"_L1);
    case VersionRole:
        return QString::number(entry->item.time(KFileItem::ModificationTime).toMSecsSinceEpoch()) + u'-' +
               QString::number(entry->item.size());
    case SelectedRole:
        return entry->selected;
    case CutRole:
        return m_cutSet.contains(entry->item.url());
    default:
        return {};
    }
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return {{NameRole, "name"},         {UrlRole, "url"},           {IconRole, "iconName"},
            {TypeRole, "typeText"},     {SizeRole, "sizeText"},     {ModifiedRole, "modifiedText"},
            {FolderRole, "folder"},     {LinkRole, "link"},         {HiddenRole, "hiddenFile"},
            {PictureRole, "picture"},   {VersionRole, "version"},   {SelectedRole, "selected"},
            {CutRole, "cut"}};
}

QString FolderModel::summary() const
{
    if (m_selectedCount == 0) {
        return m_filter.isEmpty() ? filenames::itemsText(count()) : tr("%1 found").arg(filenames::itemsText(count()));
    }
    const QString text = tr("%1 selected").arg(QLocale().toString(m_selectedCount));
    return m_selectedFolders == m_selectedCount ? text : text + u", "_s + filenames::sizeText(m_selectedSize);
}

// Selection

void FolderModel::setSelected(int row, bool selected)
{
    FolderSource::Entry &entry = m_source->entry(mapToSource(index(row, 0)).row());
    if (entry.selected != selected) {
        entry.selected = selected;
        const QModelIndex changed = index(row, 0);
        Q_EMIT dataChanged(changed, changed, {SelectedRole});
    }
}

void FolderModel::selectionTouched()
{
    int selected = 0;
    int folders = 0;
    quint64 size = 0;
    for (int row = 0; row < rowCount(); ++row) {
        const FolderSource::Entry *entry = entryAt(row);
        if (entry->selected) {
            ++selected;
            if (entry->item.isDir()) {
                ++folders;
            } else {
                size += entry->item.size();
            }
        }
    }
    m_selectedCount = selected;
    m_selectedFolders = folders;
    m_selectedSize = size;
    Q_EMIT selectionChanged();
    Q_EMIT summaryChanged();
}

void FolderModel::deselectHidden()
{
    for (int row = 0; row < m_source->rowCount(); ++row) {
        if (m_source->entry(row).selected && !mapFromSource(m_source->index(row)).isValid()) {
            m_source->entry(row).selected = false;
        }
    }
    selectionTouched();
}

void FolderModel::select(int row)
{
    if (!isValidRow(row)) {
        return;
    }
    for (int other = 0; other < rowCount(); ++other) {
        setSelected(other, other == row);
    }
    m_anchor = index(row, 0);
    setCurrentRow(row);
    selectionTouched();
}

void FolderModel::toggle(int row)
{
    if (!isValidRow(row)) {
        return;
    }
    setSelected(row, !entryAt(row)->selected);
    m_anchor = index(row, 0);
    setCurrentRow(row);
    selectionTouched();
}

void FolderModel::selectTo(int row, bool keep)
{
    if (!isValidRow(row)) {
        return;
    }
    if (!m_anchor.isValid()) {
        m_anchor = index(std::max(0, currentRow()), 0);
    }
    const int first = std::min(m_anchor.row(), row);
    const int last = std::max(m_anchor.row(), row);
    for (int other = 0; other < rowCount(); ++other) {
        const bool inside = other >= first && other <= last;
        if (inside || !keep) {
            setSelected(other, inside);
        }
    }
    setCurrentRow(row);
    selectionTouched();
}

void FolderModel::setCurrentRow(int row)
{
    m_current = isValidRow(row) ? QPersistentModelIndex(index(row, 0)) : QPersistentModelIndex();
    m_lastCurrentRow = currentRow();
    Q_EMIT currentRowChanged();
    Q_EMIT currentRowSet();
}

void FolderModel::selectAll()
{
    for (int row = 0; row < rowCount(); ++row) {
        setSelected(row, true);
    }
    if (!m_current.isValid()) {
        setCurrentRow(0);
    }
    selectionTouched();
}

void FolderModel::clearSelection()
{
    for (int row = 0; row < rowCount(); ++row) {
        setSelected(row, false);
    }
    m_anchor = QModelIndex();
    selectionTouched();
}

void FolderModel::selectRows(const QList<int> &rows, const QList<int> &kept)
{
    QSet<int> wanted(rows.cbegin(), rows.cend());
    wanted.unite(QSet<int>(kept.cbegin(), kept.cend()));
    for (int row = 0; row < rowCount(); ++row) {
        setSelected(row, wanted.contains(row));
    }
    selectionTouched();
}

QList<int> FolderModel::selectedRows() const
{
    QList<int> rows;
    for (int row = 0; row < rowCount(); ++row) {
        if (entryAt(row)->selected) {
            rows += row;
        }
    }
    return rows;
}

QList<QUrl> FolderModel::selectedUrls() const
{
    QList<QUrl> urls;
    for (int row = 0; row < rowCount(); ++row) {
        if (const FolderSource::Entry *entry = entryAt(row); entry->selected) {
            urls += entry->item.url();
        }
    }
    return urls;
}

void FolderModel::selectWhenListed(const QList<QUrl> &urls)
{
    m_pending.clear();
    for (const QUrl &url : urls) {
        const QUrl clean = filenames::cleaned(url);
        if (filenames::parentUrl(clean) == m_url) {
            m_pending.insert(clean);
        }
    }
    m_pendingFirst = true;
    applyPending();
}

void FolderModel::applyPending()
{
    if (m_pending.isEmpty()) {
        return;
    }
    QList<int> found;
    for (int row = 0; row < rowCount(); ++row) {
        if (m_pending.remove(filenames::cleaned(entryAt(row)->item.url()))) {
            found += row;
        }
    }
    if (found.isEmpty()) {
        return;
    }
    const QList<int> kept = m_pendingFirst ? QList<int>() : selectedRows();
    m_pendingFirst = false;
    selectRows(found, kept);
    m_anchor = index(found.constFirst(), 0);
    setCurrentRow(found.constFirst());
}

void FolderModel::rowsChanged()
{
    if (!m_current.isValid() && m_lastCurrentRow >= 0 && rowCount() > 0) {
        // The next item takes the place of one that was removed.
        m_current = index(std::min(m_lastCurrentRow, rowCount() - 1), 0);
    }
    if (rowCount() > 0 || !loading()) {
        m_lastCurrentRow = currentRow();
    }
    // Later, because this runs before the views see the same change. A view that
    // is given a new position now would mix up its rows, and a click on one file
    // would act on another. Also once for all the changes while a folder loads.
    m_rowsMoved = true;
    m_settleTimer.start();
}

void FolderModel::settle()
{
    if (std::exchange(m_rowsMoved, false)) {
        Q_EMIT countChanged();
        // Always, because the views move their own position with the rows too.
        Q_EMIT currentRowChanged();
    }
    applyPending();
    selectionTouched();
}

int FolderModel::findPrefix(const QString &text, int start) const
{
    const int rows = rowCount();
    for (int offset = 0; offset < rows; ++offset) {
        const int row = (std::max(0, start) + offset) % rows;
        if (entryAt(row)->name.startsWith(text, Qt::CaseInsensitive)) {
            return row;
        }
    }
    return -1;
}

QUrl FolderModel::urlAt(int row) const
{
    const FolderSource::Entry *entry = entryAt(row);
    return entry != nullptr ? entry->item.url() : QUrl();
}

QString FolderModel::fileNameAt(int row) const
{
    const FolderSource::Entry *entry = entryAt(row);
    return entry != nullptr ? entry->item.url().fileName() : QString();
}

bool FolderModel::isFolderAt(int row) const
{
    const FolderSource::Entry *entry = entryAt(row);
    return entry != nullptr && entry->item.isDir();
}

QString FolderModel::mimeTypeAt(int row) const
{
    const FolderSource::Entry *entry = entryAt(row);
    return entry != nullptr ? entry->item.determineMimeType().name() : QString();
}
