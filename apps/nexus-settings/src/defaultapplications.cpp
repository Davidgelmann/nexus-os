#include "defaultapplications.h"

#include <KApplicationTrader>
#include <KConfig>
#include <KConfigGroup>
#include <KService>

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <span>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcApplications, "nexus.settings.applications")

namespace
{

constexpr std::array WebTypes{"x-scheme-handler/http", "x-scheme-handler/https", "text/html", "application/xhtml+xml"};
constexpr std::array MailTypes{"x-scheme-handler/mailto"};
constexpr std::array FolderTypes{"inode/directory"};
constexpr std::array TextTypes{"text/plain", "text/markdown", "text/x-log", "application/json"};
constexpr std::array ImageTypes{"image/png",  "image/jpeg", "image/gif",  "image/webp", "image/bmp",
                                "image/tiff", "image/avif", "image/heif", "image/jxl"};
constexpr std::array VideoTypes{"video/mp4",       "video/x-matroska", "video/webm", "video/x-msvideo",
                                "video/quicktime", "video/mpeg",       "video/ogg"};
constexpr std::array MusicTypes{"audio/mpeg",       "audio/flac", "audio/ogg",   "audio/x-vorbis+ogg",
                                "audio/x-opus+ogg", "audio/mp4",  "audio/x-wav", "audio/aac"};

struct Role {
    const char *id;
    const char *label;
    const char *symbol;
    /// The first type decides which applications are offered. Empty: terminals.
    std::span<const char *const> types;
};

constexpr std::array Roles{
    Role{"browser", QT_TRANSLATE_NOOP("DefaultApplications", "Web browser"), "globe-symbolic", WebTypes},
    Role{"mail", QT_TRANSLATE_NOOP("DefaultApplications", "Email"), "mail-message-symbolic", MailTypes},
    Role{"files", QT_TRANSLATE_NOOP("DefaultApplications", "File manager"), "folder-symbolic", FolderTypes},
    Role{"terminal", QT_TRANSLATE_NOOP("DefaultApplications", "Terminal"), "utilities-terminal-symbolic", {}},
    Role{"text", QT_TRANSLATE_NOOP("DefaultApplications", "Text editor"), "document-edit-symbolic", TextTypes},
    Role{"image", QT_TRANSLATE_NOOP("DefaultApplications", "Image viewer"), "folder-pictures-symbolic", ImageTypes},
    Role{"video", QT_TRANSLATE_NOOP("DefaultApplications", "Video player"), "folder-videos-symbolic", VideoTypes},
    Role{"music", QT_TRANSLATE_NOOP("DefaultApplications", "Music player"), "folder-music-symbolic", MusicTypes},
};

QString idOf(const KService::Ptr &service)
{
    QString id = service->storageId();
    return id.endsWith(".desktop"_L1) ? id.chopped(8) : id;
}

KService::List candidates(const Role &role)
{
    if (role.types.empty()) {
        return KApplicationTrader::query([](const KService::Ptr &service) {
            return !service->noDisplay() && service->categories().contains("TerminalEmulator"_L1);
        });
    }
    return KApplicationTrader::queryByMimeType(QString::fromLatin1(role.types.front()),
                                               [](const KService::Ptr &service) { return !service->noDisplay(); });
}

KConfig userAssociations()
{
    return KConfig(u"mimeapps.list"_s, KConfig::NoGlobals, QStandardPaths::GenericConfigLocation);
}

KService::Ptr currentService(const Role &role)
{
    if (role.types.empty()) {
        const KConfig config(u"kdeglobals"_s, KConfig::NoGlobals);
        const QString id = config.group(u"General"_s).readEntry("TerminalService", QString());
        return id.isEmpty() ? KService::Ptr() : KService::serviceByStorageId(id);
    }
    const QString type = QString::fromLatin1(role.types.front());
    // KService's cache lags behind the file by a few seconds after a change.
    const KConfig config = userAssociations();
    const QStringList chosen = config.group(u"Default Applications"_s).readXdgListEntry(type);
    for (const QString &id : chosen) {
        if (const KService::Ptr service = KService::serviceByStorageId(id)) {
            return service;
        }
    }
    return KApplicationTrader::preferredService(type);
}

bool saveTerminal(const KService::Ptr &service)
{
    KConfig config(u"kdeglobals"_s, KConfig::NoGlobals);
    KConfigGroup general = config.group(u"General"_s);
    general.writePathEntry("TerminalApplication", service->exec());
    general.writeEntry("TerminalService", service->storageId());
    return config.sync();
}

/// Asks the same source as candidates(), because KService itself does not know
/// types of links, such as "x-scheme-handler/http".
bool canOpen(const KService::Ptr &service, const QString &type)
{
    return !KApplicationTrader::queryByMimeType(type, [&service](const KService::Ptr &found) {
                return found->storageId() == service->storageId();
            }).isEmpty();
}

/// Writes the same as KApplicationTrader::setPreferredService(), which does not
/// report errors.
bool saveTypes(const Role &role, const KService::Ptr &service)
{
    KConfig config = userAssociations();
    KConfigGroup defaults = config.group(u"Default Applications"_s);
    KConfigGroup added = config.group(u"Added Associations"_s);
    for (const char *type : role.types) {
        if (!canOpen(service, QString::fromLatin1(type))) {
            continue;
        }
        defaults.writeXdgListEntry(type, {service->storageId()});
        QStringList known = added.readXdgListEntry(type);
        known.removeAll(service->storageId());
        known.prepend(service->storageId());
        added.writeXdgListEntry(type, known);
    }
    return config.sync();
}

} // namespace

void DefaultApplications::load()
{
    m_roles.clear();
    for (const Role &role : Roles) {
        const KService::Ptr current = currentService(role);
        KService::List services = candidates(role);
        const auto isCurrent = [&](const KService::Ptr &service) {
            return service->storageId() == current->storageId();
        };
        if (current && std::ranges::none_of(services, isCurrent)) {
            services.append(current);
        }
        std::ranges::sort(services, [](const KService::Ptr &one, const KService::Ptr &other) {
            return one->name().localeAwareCompare(other->name()) < 0;
        });
        QVariantList options;
        for (const KService::Ptr &service : std::as_const(services)) {
            options.append(QVariantMap{{u"value"_s, idOf(service)}, {u"label"_s, service->name()}});
        }
        m_roles.append(QVariantMap{{u"id"_s, QString::fromLatin1(role.id)},
                                   {u"label"_s, tr(role.label)},
                                   {u"symbol"_s, QString::fromLatin1(role.symbol)},
                                   {u"current"_s, current ? idOf(current) : QString()},
                                   {u"icon"_s, current ? current->icon() : QString()},
                                   {u"options"_s, options}});
    }
    Q_EMIT rolesChanged();
}

void DefaultApplications::setDefault(const QString &roleId, const QString &application)
{
    const auto role =
        std::ranges::find_if(Roles, [&](const Role &known) { return roleId == QLatin1StringView(known.id); });
    const KService::Ptr service = KService::serviceByStorageId(application + ".desktop"_L1);
    if (role == Roles.end() || !service) {
        qCWarning(lcApplications) << "No such role or application:" << roleId << application;
        return;
    }
    if (!(role->types.empty() ? saveTerminal(service) : saveTypes(*role, service))) {
        Q_EMIT failed(tr("The choice could not be saved. Check that your settings folder can be written."));
    }
    load();
}
