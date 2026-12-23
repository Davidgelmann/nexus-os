#include "launcheractions.h"

#include <KIO/CommandLauncherJob>
#include <KService>

#include <QClipboard>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QUrlQuery>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcActions, "nexus.launcher.actions")

QUrl LauncherActions::webSearchUrl(const QString &text)
{
    QUrl url(u"https://duckduckgo.com/"_s);
    // QUrlQuery leaves a plus sign alone, which servers read as a space.
    QUrlQuery query;
    query.addQueryItem(u"q"_s, QString::fromLatin1(QUrl::toPercentEncoding(text)));
    url.setQuery(query);
    return url;
}

bool LauncherActions::hasSystemSettings() const
{
    return KService::serviceByStorageId(u"systemsettings"_s);
}

void LauncherActions::openSystemSettings(const QString &module)
{
    // Not a shell command: the module is one argument, whatever it contains.
    auto *job =
        new KIO::CommandLauncherJob(u"systemsettings"_s, module.isEmpty() ? QStringList() : QStringList{module});
    job->setDesktopName(u"systemsettings"_s);
    connect(job, &KJob::result, this, [this, job] {
        if (job->error() != KJob::NoError) {
            qCWarning(lcActions) << "Cannot open the system settings:" << job->errorString();
            Q_EMIT failed(job->errorString());
        }
    });
    job->start(); // The job deletes itself.
}

void LauncherActions::copyText(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}
