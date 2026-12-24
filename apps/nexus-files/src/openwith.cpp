#include "openwith.h"

#include "filenames.h"

#include <KApplicationTrader>
#include <KIO/ApplicationLauncherJob>
#include <KService>

#include <QCoreApplication>
#include <QDir>
#include <QProcess>

using namespace Qt::StringLiterals;

QVariantList OpenWith::applications(const QString &mimeType) const
{
    QVariantList list;
    if (mimeType.isEmpty()) {
        return list;
    }
    const KService::List services = KApplicationTrader::queryByMimeType(
        mimeType, [](const KService::Ptr &service) { return !service->noDisplay(); });
    for (const KService::Ptr &service : services) {
        list += QVariantMap{{u"id"_s, service->storageId()}, {u"label"_s, filenames::forDisplay(service->name())}};
    }
    return list;
}

void OpenWith::open(const QList<QUrl> &urls, const QString &desktopId)
{
    const KService::Ptr service = KService::serviceByStorageId(desktopId);
    if (!service || urls.isEmpty()) {
        Q_EMIT failed(tr("This application is no longer installed."));
        return;
    }
    auto *job = new KIO::ApplicationLauncherJob(service);
    job->setUrls(urls);
    connect(job, &KJob::result, this, [this, job] {
        if (job->error() != KJob::NoError && job->error() != KJob::KilledJobError) {
            Q_EMIT failed(job->errorString());
        }
    });
    job->start();
}

void OpenWith::openWindow(const QUrl &folder)
{
    const QString address = filenames::isTrash(folder) ? folder.toString() : folder.toLocalFile();
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--"_s, address}, QDir::homePath())) {
        Q_EMIT failed(tr("A new window could not be opened."));
    }
}
