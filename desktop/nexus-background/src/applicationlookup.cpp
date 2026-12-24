#include "applicationlookup.h"

#include <KService>

#include <algorithm>

QString ApplicationLookup::firstInstalled(const QStringList &desktopIds) const
{
    const auto found = std::find_if(desktopIds.cbegin(), desktopIds.cend(), [](const QString &desktopId) {
        const KService::Ptr service = KService::serviceByStorageId(desktopId);
        return service && !service->exec().isEmpty();
    });
    return found == desktopIds.cend() ? QString() : *found;
}
