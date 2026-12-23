#include "applauncher.h"

#include <KIO/ApplicationLauncherJob>
#include <KIO/OpenUrlJob>
#include <KService>
#include <KServiceAction>

#include <QLoggingCategory>

#include <algorithm>

Q_LOGGING_CATEGORY(lcLauncher, "nexus.shellkit.launcher")

namespace
{

void start(KJob *job, AppLauncher *launcher)
{
    QObject::connect(job, &KJob::result, launcher, [job, launcher] {
        if (job->error() != KJob::NoError && job->error() != KJob::KilledJobError) {
            qCWarning(lcLauncher) << "Launch failed:" << job->errorString();
            Q_EMIT launcher->failed(job->errorString());
        }
    });
    job->start(); // The job deletes itself.
}

} // namespace

bool AppLauncher::launch(const QString &desktopId)
{
    const KService::Ptr service = KService::serviceByStorageId(desktopId);
    if (!service) {
        qCWarning(lcLauncher) << "No application" << desktopId;
        Q_EMIT failed(tr("The application \"%1\" is not installed.").arg(desktopId));
        return false;
    }
    start(new KIO::ApplicationLauncherJob(service), this);
    return true;
}

bool AppLauncher::launchAction(const QString &desktopId, const QString &actionName)
{
    const KService::Ptr service = KService::serviceByStorageId(desktopId);
    if (!service) {
        qCWarning(lcLauncher) << "No application" << desktopId;
        return false;
    }
    const QList<KServiceAction> actions = service->actions();
    const auto action = std::find_if(actions.cbegin(), actions.cend(), [&actionName](const KServiceAction &candidate) {
        return candidate.name() == actionName;
    });
    if (action == actions.cend()) {
        qCWarning(lcLauncher) << desktopId << "has no action" << actionName;
        return false;
    }
    start(new KIO::ApplicationLauncherJob(*action), this);
    return true;
}

void AppLauncher::openUrl(const QUrl &url)
{
    if (!url.isValid()) {
        qCWarning(lcLauncher) << "Not a valid address:" << url;
        return;
    }
    auto *job = new KIO::OpenUrlJob(url);
    // Files from the shell are opened, never run.
    job->setRunExecutables(false);
    start(job, this);
}
