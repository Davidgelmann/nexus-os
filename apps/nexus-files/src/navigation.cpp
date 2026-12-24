#include "navigation.h"

#include "filenames.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype MaximumHistory = 100;

QUrl homeUrl()
{
    return filenames::cleaned(QUrl::fromLocalFile(QDir::homePath()));
}

QUrl urlFromText(const QString &text, const QString &directory)
{
    if (text.startsWith("file:"_L1) || text.startsWith("trash:"_L1)) {
        const QUrl url(text);
        // "trash:" alone has no path.
        return url.path().isEmpty() && filenames::isTrash(url) ? QUrl(u"trash:/"_s) : url;
    }
    if (text == "~"_L1 || text.startsWith("~/"_L1)) {
        return QUrl::fromLocalFile(QDir::homePath() + text.mid(1));
    }
    if (text.startsWith(u'/')) {
        return QUrl::fromLocalFile(text);
    }
    return QUrl::fromLocalFile(QDir::cleanPath(directory + u'/' + text));
}

QVariantMap crumb(const QString &label, const QUrl &url, const QString &symbol = {})
{
    return {{u"label"_s, label}, {u"url"_s, url}, {u"symbol"_s, symbol}};
}

} // namespace

Navigation::Navigation(QObject *parent)
    : QObject(parent)
    , m_history{homeUrl()}
{
}

bool Navigation::canGoUp() const
{
    return url().path() != "/"_L1;
}

bool Navigation::inTrash() const
{
    return filenames::isTrash(url());
}

bool Navigation::atTrashRoot() const
{
    return inTrash() && !canGoUp();
}

QString Navigation::location() const
{
    return inTrash() ? url().toDisplayString() : url().toLocalFile();
}

QVariantList Navigation::crumbs() const
{
    static const QRegularExpression trashNumber(u"^\\d+-"_s);
    QVariantList parts;
    QUrl current = url();
    const QUrl home = homeUrl();
    const bool trash = inTrash();
    while (true) {
        if (current.path() == "/"_L1) {
            parts.prepend(trash ? crumb(tr("Trash"), current, u"user-trash-symbolic"_s)
                                : crumb(tr("Computer"), current, u"drive-harddisk-symbolic"_s));
            return parts;
        }
        if (current == home) {
            parts.prepend(crumb(tr("Home"), current, u"user-home-symbolic"_s));
            return parts;
        }
        QString name = filenames::forDisplay(current.fileName());
        const QUrl parent = filenames::parentUrl(current);
        if (trash && parent.path() == "/"_L1) {
            // The trash puts the number of the drive before the name.
            name.remove(trashNumber);
        }
        parts.prepend(crumb(name, current));
        current = parent;
    }
}

void Navigation::open(const QUrl &url)
{
    const QUrl target = filenames::cleaned(url);
    if (!filenames::isSupported(target)) {
        Q_EMIT failed(tr("Files can only show folders on this computer and the trash."));
        return;
    }
    if (target == this->url()) {
        return;
    }
    m_history.resize(m_position + 1);
    m_history += target;
    if (m_history.size() > MaximumHistory) {
        m_history.removeFirst();
        --m_position;
    }
    goTo(m_history.size() - 1);
}

bool Navigation::openText(const QString &text, const QString &directory)
{
    const QUrl target = filenames::cleaned(urlFromText(text, directory));
    if (!filenames::isSupported(target)) {
        Q_EMIT failed(tr("“%1” is not a folder on this computer.").arg(filenames::forDisplay(text)));
        return false;
    }
    if (target.isLocalFile()) {
        const QString path = target.toLocalFile();
        if (!filenames::existsAt(path)) {
            Q_EMIT failed(tr("There is no folder “%1”. Check the path.").arg(filenames::forDisplay(path)));
            return false;
        }
        if (!QFileInfo(path).isDir()) {
            open(filenames::parentUrl(target));
            Q_EMIT focusRequested(target);
            return true;
        }
    }
    open(target);
    return true;
}

void Navigation::back()
{
    if (canGoBack()) {
        goTo(m_position - 1);
    }
}

void Navigation::forward()
{
    if (canGoForward()) {
        goTo(m_position + 1);
    }
}

void Navigation::up()
{
    if (canGoUp()) {
        open(filenames::parentUrl(url()));
    }
}

void Navigation::home()
{
    open(homeUrl());
}

void Navigation::replace(const QUrl &url)
{
    m_history[m_position] = filenames::cleaned(url);
    Q_EMIT urlChanged();
}

void Navigation::goTo(qsizetype position)
{
    const QUrl before = m_position < m_history.size() ? url() : QUrl();
    m_position = position;
    Q_EMIT urlChanged();

    // After going up, select the folder that the user was in.
    QUrl child = before;
    while (child.scheme() == url().scheme() && child.path().size() > 1) {
        const QUrl parent = filenames::parentUrl(child);
        if (parent == url()) {
            Q_EMIT focusRequested(child);
            return;
        }
        child = parent;
    }
}
