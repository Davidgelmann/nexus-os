#include "foldersource.h"

#include "filenames.h"
#include "kioerrors.h"

#include <KIO/Job>

#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QMimeType>
#include <QSet>

#include <chrono>

using namespace Qt::StringLiterals;

namespace
{

/// Time that finding file types may take from the interface in one go.
constexpr qint64 TypeSliceMs = 6;

/// Longer than KIO needs to show a change on its own.
constexpr auto RecheckAfter = std::chrono::milliseconds(900);

QCollator makeCollator()
{
    // Numbers are not compared by value in the C locale.
    const QLocale locale;
    QCollator collator(locale.language() == QLocale::C ? QLocale(QLocale::English) : locale);
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    return collator;
}

} // namespace

FolderSource::FolderSource(QObject *parent)
    : QAbstractListModel(parent)
    , m_collator(makeCollator())
{
    m_lister.setAutoErrorHandlingEnabled(false);
    m_lister.setDelayedMimeTypes(true);
    m_typeTimer.setSingleShot(true);
    m_typeTimer.setInterval(0);
    connect(&m_typeTimer, &QTimer::timeout, this, &FolderSource::findTypes);

    // KIO compares the time of a folder in whole seconds. After two changes
    // within one it can go on showing a file that is gone.
    m_recheckTimer.setSingleShot(true);
    m_recheckTimer.setInterval(RecheckAfter);
    connect(&m_recheckTimer, &QTimer::timeout, this, [this] {
        if (m_error.isEmpty() && !m_loading) {
            m_lister.updateDirectory(m_url);
        }
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (!m_recheckTimer.isActive()) {
            m_recheckTimer.start();
        }
    });

    connect(&m_lister, &KCoreDirLister::newItems, this, &FolderSource::add);
    connect(&m_lister, &KCoreDirLister::itemsDeleted, this, &FolderSource::remove);
    connect(&m_lister, &KCoreDirLister::refreshItems, this, &FolderSource::change);
    connect(&m_lister, &KCoreDirLister::clear, this, &FolderSource::clear);
    connect(&m_lister, &KCoreDirLister::completed, this, [this] { setLoading(false); });
    connect(&m_lister, &KCoreDirLister::canceled, this, [this] { setLoading(false); });
    connect(&m_lister, &KCoreDirLister::jobError, this, [this](KIO::Job *job) {
        if (job->error() != KJob::KilledJobError) {
            setError(kioerrors::text(*job));
        }
    });
    connect(&m_lister, &KCoreDirLister::redirection, this, [this](const QUrl & /*from*/, const QUrl &to) {
        m_url = filenames::cleaned(to);
        watch();
        Q_EMIT renamed(m_url);
    });
}

FolderSource::~FolderSource()
{
    // The lister reports its end, when the entries are already gone.
    m_lister.disconnect(this);
    m_lister.stop();
}

void FolderSource::open(const QUrl &url)
{
    m_url = url;
    setError({});
    clear();
    setLoading(true);
    watch();
    m_lister.openUrl(url);
}

void FolderSource::watch()
{
    m_recheckTimer.stop();
    if (const QStringList before = m_watcher.directories(); !before.isEmpty()) {
        m_watcher.removePaths(before);
    }
    if (m_url.isLocalFile() && QFileInfo(m_url.toLocalFile()).isDir()) {
        m_watcher.addPath(m_url.toLocalFile());
    }
}

void FolderSource::refresh()
{
    if (m_error.isEmpty()) {
        m_lister.updateDirectory(m_url);
    } else {
        // Try again, for example after a drive came back.
        const QUrl url = m_url;
        m_lister.forgetDirs(url);
        setError({});
        clear();
        setLoading(true);
        watch();
        m_lister.openUrl(url, KCoreDirLister::Reload);
    }
}

void FolderSource::setShowHidden(bool show)
{
    if (m_lister.showHiddenFiles() != show) {
        m_lister.setShowHiddenFiles(show);
        m_lister.emitChanges();
    }
}

int FolderSource::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_entries.size());
}

QVariant FolderSource::data(const QModelIndex & /*index*/, int /*role*/) const
{
    return {};
}

FolderSource::Entry FolderSource::makeEntry(const KFileItem &item) const
{
    const QString name = filenames::forDisplay(item.text());
    const bool known = item.isDir() || item.isMimeTypeKnown();
    // Before the content was read, this goes by the file's ending only.
    const QMimeType type = item.currentMimeType();
    return {.item = item,
            .name = name,
            .sortKey = m_collator.sortKey(name),
            .typeText = item.isDir() ? tr("Folder") : type.comment(),
            .iconName = known ? item.iconName() : type.iconName(),
            .typeKnown = known};
}

void FolderSource::add(const KFileItemList &items)
{
    if (items.isEmpty()) {
        return;
    }
    const int first = rowCount();
    beginInsertRows({}, first, first + static_cast<int>(items.size()) - 1);
    m_entries.reserve(m_entries.size() + static_cast<std::size_t>(items.size()));
    for (const KFileItem &item : items) {
        m_entries.push_back(makeEntry(item));
    }
    endInsertRows();
    m_typeTimer.start();
}

void FolderSource::remove(const KFileItemList &items)
{
    QSet<QUrl> gone;
    for (const KFileItem &item : items) {
        gone.insert(item.url());
        // KIO reports the folder itself when it was deleted or unmounted.
        if (filenames::cleaned(item.url()) == filenames::cleaned(m_url)) {
            setError(tr("The folder “%1” no longer exists.").arg(filenames::forDisplay(m_url.fileName())));
            clear();
            return;
        }
    }
    int last = rowCount() - 1;
    while (last >= 0) {
        if (!gone.contains(entry(last).item.url())) {
            --last;
            continue;
        }
        int first = last;
        while (first > 0 && gone.contains(entry(first - 1).item.url())) {
            --first;
        }
        beginRemoveRows({}, first, last);
        m_entries.erase(m_entries.begin() + first, m_entries.begin() + last + 1);
        endRemoveRows();
        last = first - 1;
    }
    m_nextType = 0;
    m_typeTimer.start();
}

void FolderSource::change(const QList<QPair<KFileItem, KFileItem>> &items)
{
    QHash<QUrl, KFileItem> changes;
    for (const auto &[before, after] : items) {
        changes.insert(before.url(), after);
    }
    for (int row = 0; row < rowCount(); ++row) {
        const auto found = changes.constFind(entry(row).item.url());
        if (found == changes.cend()) {
            continue;
        }
        const bool selected = entry(row).selected;
        entry(row) = makeEntry(*found);
        entry(row).selected = selected;
        Q_EMIT dataChanged(index(row), index(row));
    }
    m_nextType = 0;
    m_typeTimer.start();
}

void FolderSource::findTypes()
{
    // Reading files over a slow connection would freeze the window.
    QElapsedTimer timer;
    timer.start();
    for (; m_nextType < m_entries.size(); ++m_nextType) {
        if (timer.elapsed() >= TypeSliceMs) {
            m_typeTimer.start();
            return;
        }
        Entry &entry = m_entries[m_nextType];
        if (entry.typeKnown) {
            continue;
        }
        entry.typeKnown = true;
        if (entry.item.isSlow()) {
            continue;
        }
        const QString type = entry.item.determineMimeType().comment();
        const QString icon = entry.item.iconName();
        if (type != entry.typeText || icon != entry.iconName) {
            entry.typeText = type;
            entry.iconName = icon;
            const QModelIndex changed = index(static_cast<int>(m_nextType));
            Q_EMIT dataChanged(changed, changed);
        }
    }
}

void FolderSource::clear()
{
    m_nextType = 0;
    if (!m_entries.empty()) {
        beginResetModel();
        m_entries.clear();
        endResetModel();
    }
}

void FolderSource::setLoading(bool loading)
{
    if (m_loading != loading) {
        m_loading = loading;
        Q_EMIT loadingChanged();
    }
}

void FolderSource::setError(const QString &error)
{
    if (m_error != error) {
        m_error = error;
        Q_EMIT errorChanged();
    }
}
