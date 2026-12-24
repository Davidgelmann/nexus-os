#include "userinfo.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFileInfo>

#include <array>
#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{

QString service()
{
    return u"org.freedesktop.Accounts"_s;
}

QString nameFromSystem()
{
    std::array<char, 16384> buffer{};
    passwd entry{};
    passwd *found = nullptr;
    if (getpwuid_r(getuid(), &entry, buffer.data(), buffer.size(), &found) != 0 || found == nullptr) {
        return {};
    }
    // The first field of the comment is the full name.
    const QString fullName = QString::fromLocal8Bit(found->pw_gecos).section(u',', 0, 0).trimmed();
    return fullName.isEmpty() ? QString::fromLocal8Bit(found->pw_name) : fullName;
}

QString pictureFromHome()
{
    const QFileInfo file(QDir::homePath() + "/.face"_L1);
    return file.isFile() && file.isReadable() ? file.filePath() : QString();
}

} // namespace

UserInfo::UserInfo(QObject *parent)
    : QObject(parent)
    , m_name(nameFromSystem())
    , m_picture(pictureFromHome())
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage call =
        QDBusMessage::createMethodCall(service(), u"/org/freedesktop/Accounts"_s, service(), u"FindUserById"_s);
    call << qint64(getuid());
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, bus](QDBusPendingCallWatcher *finished) mutable {
        finished->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *finished;
        if (reply.isError()) {
            return; // Not installed. The names from the system stay.
        }
        m_account = reply.value().path();
        bus.connect(service(), m_account, u"org.freedesktop.Accounts.User"_s, u"Changed"_s, this, SLOT(readAccount()));
        readAccount();
    });
}

void UserInfo::readAccount()
{
    QDBusMessage call =
        QDBusMessage::createMethodCall(service(), m_account, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    call << u"org.freedesktop.Accounts.User"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *finished;
        if (reply.isError()) {
            return;
        }
        const QVariantMap account = reply.value();
        const QString realName = account.value(u"RealName"_s).toString().simplified();
        const QFileInfo icon(account.value(u"IconFile"_s).toString());
        set(realName.isEmpty() ? nameFromSystem() : realName,
            icon.isFile() && icon.isReadable() ? icon.filePath() : pictureFromHome());
    });
    // The watcher has a parent and deletes itself.
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
}

void UserInfo::set(const QString &name, const QString &picture)
{
    // A new picture can have the old path, so this always tells QML.
    m_name = name;
    m_picture = picture;
    Q_EMIT changed();
}
