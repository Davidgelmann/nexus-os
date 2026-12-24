#include "notificationtext.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>
#include <QStringList>
#include <QUrl>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace
{

// Enough for any toast or history card, and cheap to lay out.
constexpr qsizetype MaximumLength = 2000;
constexpr qsizetype MaximumDepth = 16;
// Elements without text need memory and layout time too.
constexpr qsizetype MaximumMarkup = 4 * MaximumLength;
constexpr qsizetype MaximumLink = 2000;

QString plainMarkup(const QString &text)
{
    return text.left(MaximumLength).toHtmlEscaped().replace(u'\n', "<br>"_L1);
}

} // namespace

bool nexus::isSafeLink(const QString &link, LinkPolicy links)
{
    if (link.size() > MaximumLink) {
        return false;
    }
    const QUrl url(link, QUrl::StrictMode);
    if (!url.isValid()) {
        return false;
    }
    const QString scheme = url.scheme();
    if (scheme == "http"_L1 || scheme == "https"_L1) {
        return !url.host().isEmpty();
    }
    return scheme == "mailto"_L1 || (links == LinkPolicy::WebAndFiles && url.isLocalFile() && url.host().isEmpty());
}

QString nexus::safeMarkup(const QString &text, LinkPolicy links)
{
    if (text.isEmpty()) {
        return {};
    }
    // The library sends a whole document, the job tracker only a fragment.
    const bool isDocument = text.startsWith("<?xml"_L1);
    QXmlStreamReader reader(isDocument ? text : "<html>"_L1 + text + "</html>"_L1);
    // No entity of a document type may be expanded.
    reader.setEntityExpansionLimit(0);

    QString result;
    QStringList open; // End tag for each open element, empty for dropped ones.
    qsizetype length = 0;
    bool visible = false;
    while (!reader.atEnd() && length < MaximumLength && result.size() < MaximumMarkup) {
        switch (reader.readNext()) {
        case QXmlStreamReader::StartElement: {
            const QStringView name = reader.name();
            QString endTag;
            if (open.size() >= MaximumDepth) {
                // Dropped, but its text stays.
            } else if (name == "b"_L1 || name == "i"_L1 || name == "u"_L1) {
                result += "<%1>"_L1.arg(name);
                endTag = "</%1>"_L1.arg(name);
            } else if (name == "a"_L1) {
                const QString link = reader.attributes().value("href"_L1).toString();
                if (isSafeLink(link, links)) {
                    result += "<a href=\""_L1 + link.toHtmlEscaped() + "\">"_L1;
                    endTag = u"</a>"_s;
                }
            } else if (name == "br"_L1) {
                result += "<br>"_L1;
            } else if (name == "img"_L1) {
                const QStringView description = reader.attributes().value("alt"_L1);
                result += description.left(MaximumLength - length).toString().toHtmlEscaped();
                length += description.size();
                visible = visible || !description.trimmed().isEmpty();
            }
            open.append(endTag);
            break;
        }
        case QXmlStreamReader::EndElement:
            if (!open.isEmpty()) {
                result += open.takeLast();
            }
            break;
        case QXmlStreamReader::Characters: {
            const QStringView part = reader.text().left(MaximumLength - length);
            result += part.toString().toHtmlEscaped();
            length += part.size();
            visible = visible || !part.trimmed().isEmpty();
            break;
        }
        default:
            break;
        }
    }
    if (reader.hasError()) {
        return plainMarkup(text);
    }
    if (!visible) {
        return {};
    }
    if (length >= MaximumLength || result.size() >= MaximumMarkup) {
        result += u'…';
    }
    while (!open.isEmpty()) {
        result += open.takeLast();
    }
    return result;
}

QString nexus::safeIconName(const QString &name)
{
    if (!name.contains(u'/')) {
        return name;
    }
    constexpr qint64 maximumSize = 10LL * 1024 * 1024;
    const QString path = name.startsWith("file://"_L1) ? QUrl(name).toLocalFile() : name;
    const QFileInfo file(path);
    return file.isAbsolute() && file.isFile() && file.size() <= maximumSize ? path : QString();
}

QString nexus::timeText(const QDateTime &time, const QDateTime &now)
{
    if (!time.isValid()) {
        return {};
    }
    const QDateTime local = time.toLocalTime();
    const qint64 seconds = local.secsTo(now);
    if (seconds < 60) {
        return QCoreApplication::translate("NotificationText", "now");
    }
    if (seconds < 3600) {
        return QCoreApplication::translate("NotificationText", "%1 min").arg(seconds / 60);
    }
    const QLocale locale;
    QString clock = locale.toString(local.time(), QLocale::ShortFormat);
    const qint64 days = local.date().daysTo(now.toLocalTime().date());
    if (days == 0) {
        return clock;
    }
    if (days < 7) {
        return locale.dayName(local.date().dayOfWeek(), QLocale::ShortFormat) + u' ' + clock;
    }
    return locale.toString(local.date(), QLocale::ShortFormat);
}
