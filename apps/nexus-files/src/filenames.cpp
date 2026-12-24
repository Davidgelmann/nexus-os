#include "filenames.h"

#include <KFileUtils>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype MaximumNameBytes = 255;

QString tr(const char *text)
{
    return QCoreApplication::translate("filenames", text);
}

bool turnsDirection(QChar character)
{
    const char16_t code = character.unicode();
    return code == 0x061C || code == 0x200E || code == 0x200F || (code >= 0x202A && code <= 0x202E) ||
           (code >= 0x2066 && code <= 0x2069);
}

} // namespace

QString filenames::forDisplay(const QString &name)
{
    QString text = name;
    for (QChar &character : text) {
        const char16_t code = character.unicode();
        if (code == u'\n' || code == u'\r') {
            character = QChar(u'\u23CE');
        } else if (code < 0x20 || (code >= 0x7F && code < 0xA0) || code == 0x2028 || code == 0x2029 ||
                   turnsDirection(character)) {
            character = QChar(u'\uFFFD');
        }
    }
    return text;
}

QUrl filenames::childUrl(const QUrl &folder, const QString &name)
{
    QUrl url = folder;
    const QString path = folder.path();
    url.setPath(path.endsWith(u'/') ? path + name : path + u'/' + name, QUrl::DecodedMode);
    return url;
}

QUrl filenames::parentUrl(const QUrl &url)
{
    return cleaned(cleaned(url).adjusted(QUrl::RemoveFilename));
}

QUrl filenames::cleaned(const QUrl &url)
{
    return url.adjusted(QUrl::NormalizePathSegments | QUrl::StripTrailingSlash | QUrl::RemoveQuery |
                        QUrl::RemoveFragment);
}

bool filenames::isTrash(const QUrl &url)
{
    return url.scheme() == "trash"_L1;
}

bool filenames::isSupported(const QUrl &url)
{
    if (!url.isValid() || url.path().isEmpty()) {
        return false;
    }
    if (isTrash(url)) {
        return true;
    }
    return url.isLocalFile() && (url.host().isEmpty() || url.host() == "localhost"_L1) && url.path().startsWith(u'/');
}

QList<QUrl> filenames::itemsToChange(const QList<QUrl> &urls)
{
    QList<QUrl> result;
    for (const QUrl &url : urls) {
        const QUrl clean = cleaned(url);
        if (!isSupported(clean) || QDir::cleanPath(clean.path()) == "/"_L1) {
            return {};
        }
        if (!result.contains(clean)) {
            result += clean;
        }
    }
    return result;
}

bool filenames::existsAt(const QString &path)
{
    struct stat information = {};
    return ::lstat(QFile::encodeName(path).constData(), &information) == 0;
}

bool filenames::sameFile(const QString &first, const QString &second)
{
    struct stat one = {};
    struct stat two = {};
    return ::stat(QFile::encodeName(first).constData(), &one) == 0 &&
           ::stat(QFile::encodeName(second).constData(), &two) == 0 && one.st_dev == two.st_dev &&
           one.st_ino == two.st_ino;
}

bool filenames::isInside(const QUrl &folder, const QUrl &source)
{
    if (!folder.isLocalFile() || !source.isLocalFile()) {
        return false;
    }
    const QFileInfo sourceInfo(source.toLocalFile());
    // A link is copied and moved as a link, so it may go into its target.
    if (sourceInfo.isSymLink() || !sourceInfo.isDir()) {
        return false;
    }
    const QString inner = QFileInfo(folder.toLocalFile()).canonicalFilePath();
    const QString outer = sourceInfo.canonicalFilePath();
    if (inner.isEmpty() || outer.isEmpty()) {
        return false;
    }
    return inner == outer || inner.startsWith(outer.endsWith(u'/') ? outer : outer + u'/');
}

QString filenames::problemWithName(const QUrl &folder, const QString &name, const QString &current)
{
    if (name.trimmed().isEmpty()) {
        return tr("Enter a name.");
    }
    if (name == "."_L1 || name == ".."_L1) {
        return tr("This name is reserved. Choose another one.");
    }
    if (name.contains(u'/') || name.contains(QChar::Null)) {
        return tr("A name cannot contain a slash (/).");
    }
    if (QFile::encodeName(name).size() > MaximumNameBytes) {
        return tr("This name is too long.");
    }
    if (name == current || !folder.isLocalFile()) {
        return {};
    }
    const QString path = childUrl(folder, name).toLocalFile();
    // On FAT drives "a" and "A" are the same file, which can be renamed.
    const bool onlyCaseChanges =
        name.compare(current, Qt::CaseInsensitive) == 0 && sameFile(path, childUrl(folder, current).toLocalFile());
    if (existsAt(path) && !onlyCaseChanges) {
        return tr("Something with this name already exists here.");
    }
    return {};
}

QString filenames::freeName(const QUrl &folder, const QString &name)
{
    QString candidate = name;
    do {
        candidate = KFileUtils::makeSuggestedName(candidate);
    } while (folder.isLocalFile() && existsAt(childUrl(folder, candidate).toLocalFile()));
    return candidate;
}

QString filenames::sizeText(quint64 bytes)
{
    if (bytes == 1) {
        return tr("1 byte");
    }
    return QLocale().formattedDataSize(static_cast<qint64>(bytes), 1, QLocale::DataSizeTraditionalFormat);
}

QString filenames::itemsText(int count)
{
    return count == 1 ? tr("1 item") : tr("%1 items").arg(QLocale().toString(count));
}
