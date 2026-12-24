#include "installedapplications.h"

#include <KApplicationTrader>
#include <KService>

#include <algorithm>

using namespace Qt::StringLiterals;

QVariantList InstalledApplications::describe(const QStringList &ids)
{
    QVariantList result;
    for (const QString &id : ids) {
        const KService::Ptr service = KService::serviceByStorageId(id + ".desktop"_L1);
        result.append(QVariantMap{{u"id"_s, id},
                                  {u"name"_s, service ? service->name() : id},
                                  {u"icon"_s, service ? service->icon() : u"application-x-executable"_s},
                                  {u"installed"_s, bool(service)}});
    }
    return result;
}

QVariantList InstalledApplications::list(const QStringList &without)
{
    KService::List services = KApplicationTrader::query([&without](const KService::Ptr &service) {
        return !service->noDisplay() && !without.contains(service->desktopEntryName()) &&
               service->storageId() == service->desktopEntryName() + ".desktop"_L1;
    });
    std::ranges::sort(services, [](const KService::Ptr &one, const KService::Ptr &other) {
        return one->name().localeAwareCompare(other->name()) < 0;
    });
    QVariantList result;
    for (const KService::Ptr &service : std::as_const(services)) {
        result.append(QVariantMap{
            {u"value"_s, service->desktopEntryName()}, {u"label"_s, service->name()}, {u"icon"_s, service->icon()}});
    }
    return result;
}
