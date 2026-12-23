#include "pinnedapps.h"

#include <KService>

#include <QUrl>

using namespace Qt::StringLiterals;

namespace
{

const auto Scheme = "applications"_L1;
const auto Suffix = ".desktop"_L1;

QString withoutSuffix(QString name)
{
    if (name.endsWith(Suffix)) {
        name.chop(Suffix.size());
    }
    return name;
}

} // namespace

QString nexus::launcherUrl(const QString &desktopId)
{
    QUrl url;
    url.setScheme(Scheme);
    url.setPath(withoutSuffix(desktopId) + Suffix);
    return url.toString(QUrl::FullyEncoded);
}

QString nexus::desktopId(const QUrl &launcherUrl)
{
    if (launcherUrl.scheme() == Scheme) {
        return withoutSuffix(launcherUrl.path());
    }
    if (launcherUrl.isLocalFile() && launcherUrl.path().endsWith(Suffix)) {
        const KService::Ptr service = KService::serviceByDesktopPath(launcherUrl.toLocalFile());
        return service ? withoutSuffix(service->storageId()) : QString();
    }
    return {};
}

bool nexus::isInstalled(const QString &desktopId)
{
    return KService::serviceByStorageId(desktopId) != nullptr;
}

QStringList nexus::mergePinnedApps(const QStringList &stored, const QStringList &before, const QStringList &after)
{
    QStringList result = after;
    QString previous;
    for (const QString &app : stored) {
        if (!before.contains(app) && !result.contains(app)) {
            // indexOf() gives -1 without a predecessor, which means the front.
            result.insert(result.indexOf(previous) + 1, app);
        }
        // An application that was unpinned cannot be an anchor.
        if (result.contains(app)) {
            previous = app;
        }
    }
    return result;
}
