#include "statusnotifieritem.h"

#include "dbusvalue.h"

#include <KWaylandExtras>
#include <KWindowSystem>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDirIterator>
#include <QFileInfo>
#include <QFuture>
#include <QLoggingCategory>
#include <QTextDocumentFragment>
#include <QtEndian>

#include <chrono>
#include <cstring>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcItem, "nexus.panel.trayitem")

namespace
{

constexpr qsizetype MaximumText = 400;
constexpr int MaximumIconSide = 1024;
constexpr qint64 MaximumIconFile = 10LL * 1024 * 1024;
constexpr int MaximumSearch = 2000;
constexpr qsizetype MaximumIconFiles = 20;

QString itemInterface()
{
    return u"org.kde.StatusNotifierItem"_s;
}

} // namespace

StatusNotifierItem::StatusNotifierItem(const QString &address, QObject *parent)
    : QObject(parent)
    , m_service(address.section(u'/', 0, 0))
    , m_path(address.mid(m_service.size()))
{
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(std::chrono::milliseconds(20));
    connect(&m_refreshTimer, &QTimer::timeout, this, &StatusNotifierItem::refresh);

    QDBusConnection bus = QDBusConnection::sessionBus();
    for (const auto &signal : {"NewTitle"_L1, "NewIcon"_L1, "NewAttentionIcon"_L1, "NewOverlayIcon"_L1, "NewToolTip"_L1,
                               "NewStatus"_L1, "NewMenu"_L1, "NewIconThemePath"_L1}) {
        bus.connect(m_service, m_path, itemInterface(), signal, this, SLOT(scheduleRefresh()));
    }
    refresh();
}

void StatusNotifierItem::refresh()
{
    QDBusMessage message =
        QDBusMessage::createMethodCall(m_service, m_path, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    message << itemInterface();
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *finished;
        if (reply.isError()) {
            qCWarning(lcItem) << "Cannot read tray item" << m_service << m_path << reply.error().message();
            return;
        }
        applyValues(nexus::fromDBus(reply.value()).toMap());
    });
}

void StatusNotifierItem::applyValues(const QVariantMap &values)
{
    m_values = values;
    m_loaded = true;
    const QString themePath = values.value(u"IconThemePath"_s).toString();
    m_icon = QIcon();
    for (const QString &prefix :
         needsAttention() ? QStringList{u"AttentionIcon"_s, u"Icon"_s} : QStringList{u"Icon"_s}) {
        if (m_icon.isNull()) {
            m_icon = iconFromName(values.value(prefix + "Name"_L1).toString(), themePath);
        }
        if (m_icon.isNull()) {
            m_icon = iconFromPixmaps(values.value(prefix + "Pixmap"_L1).toList());
        }
    }
    if (m_icon.isNull()) {
        m_icon = QIcon::fromTheme(u"application-x-executable"_s);
    }
    Q_EMIT changed();
}

QString StatusNotifierItem::title() const
{
    for (const QString &key : {u"Title"_s, u"Id"_s}) {
        const QString text = m_values.value(key).toString().simplified().left(MaximumText);
        if (!text.isEmpty()) {
            return text;
        }
    }
    return tr("Application");
}

QString StatusNotifierItem::tooltip() const
{
    // Icon name, icon data, title and text.
    const QVariantList parts = m_values.value(u"ToolTip"_s).toList();
    const QString heading = plainText(parts.value(2).toString());
    const QString text = plainText(parts.value(3).toString());
    if (heading.isEmpty()) {
        return text.isEmpty() ? title() : text;
    }
    return text.isEmpty() ? heading : heading + u'\n' + text;
}

QString StatusNotifierItem::menuPath() const
{
    const QString path = m_values.value(u"Menu"_s).toString();
    // Applications without a menu use one of these.
    return path == "/"_L1 || path == "/NO_DBUSMENU"_L1 ? QString() : path;
}

QIcon StatusNotifierItem::iconFromPixmaps(const QVariantList &pixmaps)
{
    QIcon icon;
    for (const QVariant &entry : pixmaps) {
        const QVariantList parts = entry.toList();
        const int width = parts.value(0).toInt();
        const int height = parts.value(1).toInt();
        const QByteArray data = parts.value(2).toByteArray();
        if (width <= 0 || height <= 0 || width > MaximumIconSide || height > MaximumIconSide ||
            data.size() < qsizetype(width) * height * 4) {
            continue;
        }
        QImage image(width, height, QImage::Format_ARGB32);
        for (int y = 0; y < height; ++y) {
            qFromBigEndian<quint32>(data.constData() + (qsizetype(y) * width * 4), width, image.scanLine(y));
        }
        icon.addPixmap(QPixmap::fromImage(image));
    }
    return icon;
}

QIcon StatusNotifierItem::iconFromName(const QString &name, const QString &themePath)
{
    if (name.isEmpty()) {
        return {};
    }
    if (name.startsWith(u'/')) {
        // Reading a pipe or a device could take for ever.
        const QFileInfo file(name);
        if (!file.isFile() || file.size() > MaximumIconFile) {
            return {};
        }
        const QIcon icon(name);
        return icon.pixmap(16).isNull() ? QIcon() : icon;
    }
    if (themePath.startsWith(u'/') && !name.contains(u'/')) {
        QIcon icon;
        // All sizes together make one icon.
        for (const QString &file : iconFiles(name, themePath).files) {
            icon.addFile(file);
        }
        if (!icon.isNull() && !icon.pixmap(16).isNull()) {
            return icon;
        }
    }
    return QIcon::hasThemeIcon(name) ? QIcon::fromTheme(name) : QIcon();
}

StatusNotifierItem::IconFiles StatusNotifierItem::iconFiles(const QString &name, const QString &folder)
{
    const QStringList wanted{name + ".svg"_L1, name + ".png"_L1};
    IconFiles result;
    QDirIterator entries(folder, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    // An application can name any folder, also the root of the file system.
    while (result.searched < MaximumSearch && result.files.size() < MaximumIconFiles && entries.hasNext()) {
        const QFileInfo entry = entries.nextFileInfo();
        ++result.searched;
        if (wanted.contains(entry.fileName()) && entry.isFile() && entry.size() <= MaximumIconFile) {
            result.files.append(entry.filePath());
        }
    }
    return result;
}

QString StatusNotifierItem::plainText(const QString &text)
{
    const QString limited = text.left(10 * MaximumText);
    const QString plain =
        Qt::mightBeRichText(limited) ? QTextDocumentFragment::fromHtml(limited).toPlainText() : limited;
    return plain.trimmed().left(MaximumText);
}

void StatusNotifierItem::activate(QWindow *window, int x, int y)
{
    if (window == nullptr || !KWindowSystem::isPlatformWayland()) {
        sendActivate(x, y);
        return;
    }
    // KWin lets the application raise its window only with this token.
    KWaylandExtras::xdgActivationToken(window, QString()).then(this, [this, x, y](const QString &token) {
        if (!token.isEmpty()) {
            QDBusMessage message =
                QDBusMessage::createMethodCall(m_service, m_path, itemInterface(), u"ProvideXdgActivationToken"_s);
            message << token;
            // Many applications do not have this method, which is fine.
            QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
        }
        sendActivate(x, y);
    });
}

void StatusNotifierItem::sendActivate(int x, int y)
{
    QDBusMessage message = QDBusMessage::createMethodCall(m_service, m_path, itemInterface(), u"Activate"_s);
    message << x << y;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        if (finished->isError() && finished->error().type() == QDBusError::UnknownMethod) {
            Q_EMIT menuRequested();
        }
    });
}

void StatusNotifierItem::secondaryActivate(int x, int y)
{
    send(u"SecondaryActivate"_s, {x, y});
}

void StatusNotifierItem::contextMenu(int x, int y)
{
    send(u"ContextMenu"_s, {x, y});
}

void StatusNotifierItem::scroll(int delta, bool horizontal)
{
    send(u"Scroll"_s, {delta, horizontal ? u"horizontal"_s : u"vertical"_s});
}

void StatusNotifierItem::send(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createMethodCall(m_service, m_path, itemInterface(), method);
    message.setArguments(arguments);
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
}
