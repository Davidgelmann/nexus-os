#include "fileproperties.h"

#include "filenames.h"

#include <KCoreDirLister>

#include <QLocale>

using namespace Qt::StringLiterals;

namespace
{

QString timeText(const QDateTime &time)
{
    return time.isValid() ? QLocale().toString(time.toLocalTime(), QLocale::ShortFormat) : QString();
}

} // namespace

FileProperties::~FileProperties()
{
    stop();
}

void FileProperties::stop()
{
    if (m_job) {
        m_job->disconnect(this);
        m_job->kill();
        m_job = nullptr;
    }
}

void FileProperties::setUrls(const QList<QUrl> &urls)
{
    stop();
    m_urls = urls;
    m_name.clear();
    m_iconName.clear();
    m_rows.clear();
    m_sizeText.clear();
    if (urls.isEmpty()) {
        Q_EMIT changed();
        Q_EMIT sizeChanged();
        return;
    }

    KFileItemList items;
    for (const QUrl &url : urls) {
        // Files in the trash are only known to the lister, which holds the
        // folder that is shown.
        const KFileItem known = KCoreDirLister::cachedItemForUrl(url);
        items += known.isNull() ? KFileItem(url) : known;
    }
    if (items.size() == 1) {
        describe(items.constFirst());
    } else {
        m_name = filenames::itemsText(static_cast<int>(items.size()));
        m_iconName = u"document-multiple"_s;
        const QUrl folder = filenames::parentUrl(urls.constFirst());
        addRow(tr("Location"), filenames::forDisplay(folder.toDisplayString(QUrl::PreferLocalFile)));
    }
    Q_EMIT changed();
    startCounting(items);
}

void FileProperties::addRow(const QString &label, const QString &value)
{
    if (!value.isEmpty()) {
        m_rows += QVariantMap{{u"label"_s, label}, {u"value"_s, value}};
    }
}

void FileProperties::describe(const KFileItem &item)
{
    m_name = filenames::forDisplay(item.text());
    m_iconName = item.iconName();
    const QString type = item.isDir() ? tr("Folder") : item.mimeComment();
    addRow(tr("Type"), item.isLink() ? tr("Link to: %1").arg(type) : type);
    if (item.isLink()) {
        addRow(tr("Link target"), filenames::forDisplay(item.linkDest()));
    }
    const QString original = item.entry().stringValue(KIO::UDSEntry::UDS_EXTRA);
    if (filenames::isTrash(item.url()) && !original.isEmpty()) {
        addRow(tr("Original location"), filenames::forDisplay(original));
        const QString deleted = item.entry().stringValue(KIO::UDSEntry::UDS_EXTRA + 1);
        addRow(tr("Deleted"), timeText(QDateTime::fromString(deleted, Qt::ISODate)));
    } else {
        const QUrl folder = filenames::parentUrl(item.url());
        addRow(tr("Location"), filenames::forDisplay(folder.toDisplayString(QUrl::PreferLocalFile)));
    }
    addRow(tr("Modified"), timeText(item.time(KFileItem::ModificationTime)));
    addRow(tr("Created"), timeText(item.time(KFileItem::CreationTime)));
    addRow(tr("Opened"), timeText(item.time(KFileItem::AccessTime)));
    if (item.permissions() != KFileItem::Unknown) {
        const auto mode = static_cast<int>(item.permissions());
        const bool folder = item.isDir();
        addRow(tr("Owner"), u"%1: %2"_s.arg(item.user(), accessText(mode >> 6, folder)));
        addRow(tr("Group"), u"%1: %2"_s.arg(item.group(), accessText(mode >> 3, folder)));
        addRow(tr("Others"), accessText(mode, folder));
    }
}

QString FileProperties::accessText(int bits, bool folder)
{
    const bool read = (bits & 4) != 0;
    const bool write = (bits & 2) != 0;
    const bool execute = (bits & 1) != 0;
    if (folder) {
        // Without the right to enter, the other two are of no use.
        if (!execute) {
            return tr("No access");
        }
        return read && write ? tr("Open and change") : read ? tr("Open") : tr("Limited access");
    }
    QString text = read && write ? tr("Read and write") : read ? tr("Read") : write ? tr("Write") : QString();
    if (execute) {
        text = text.isEmpty() ? tr("Run") : text + tr(", run");
    }
    return text.isEmpty() ? tr("No access") : text;
}

void FileProperties::startCounting(const KFileItemList &items)
{
    if (items.size() == 1 && (!items.constFirst().isDir() || items.constFirst().isLink())) {
        // The size of a link to a folder is not the size of the folder.
        m_sizeText = items.constFirst().isDir() ? QString() : filenames::sizeText(items.constFirst().size());
        Q_EMIT sizeChanged();
        return;
    }
    m_job = KIO::directorySize(items);
    connect(m_job, &KJob::processedAmountChanged, this, [this] { updateSize(false); });
    connect(m_job, &KJob::result, this, [this] {
        updateSize(true);
        m_job = nullptr;
        Q_EMIT sizeChanged();
    });
    m_sizeText = tr("Counting…");
    Q_EMIT sizeChanged();
}

void FileProperties::updateSize(bool complete)
{
    if (!m_job) {
        return;
    }
    if (complete && m_job->error() != KJob::NoError) {
        m_sizeText = tr("Could not be counted completely: %1").arg(m_job->errorString());
    } else {
        // Folders have a size of their own, which would look odd without files.
        const auto files = static_cast<int>(m_job->totalFiles());
        m_sizeText = files == 0 ? tr("No files")
                     : files == 1
                         ? tr("%1 in 1 file").arg(filenames::sizeText(m_job->totalSize()))
                         : tr("%1 in %2 files").arg(filenames::sizeText(m_job->totalSize()), QLocale().toString(files));
    }
    Q_EMIT sizeChanged();
}
