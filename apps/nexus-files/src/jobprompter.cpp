#include "jobprompter.h"

#include "filenames.h"
#include "filetask.h"

#include <KJob>

#include <QDateTime>
#include <QFile>
#include <QLocale>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace
{

struct Place {
    bool exists = false;
    bool folder = false;
    bool link = false;
    bool regular = false;
};

Place lookAt(const QUrl &url)
{
    struct stat information = {};
    if (!url.isLocalFile() || ::lstat(QFile::encodeName(url.toLocalFile()).constData(), &information) != 0) {
        return {};
    }
    return {.exists = true,
            .folder = S_ISDIR(information.st_mode),
            .link = S_ISLNK(information.st_mode),
            .regular = S_ISREG(information.st_mode)};
}

QString details(KIO::filesize_t size, const QDateTime &modified, bool folder)
{
    QStringList parts;
    if (!folder && size != static_cast<KIO::filesize_t>(-1)) {
        parts += filenames::sizeText(size);
    }
    if (modified.isValid()) {
        parts += QLocale().toString(modified.toLocalTime(), QLocale::ShortFormat);
    }
    return parts.join(u", "_s);
}

/// Whether KIO can put `source` in the place of `target` without a loss that
/// the user did not agree to.
bool canReplace(const QUrl &source, const QUrl &target, const Place &from, const Place &there,
                KIO::RenameDialog_Options options)
{
    if (!options.testFlag(KIO::RenameDialog_Overwrite) || options.testFlag(KIO::RenameDialog_OverwriteItself)) {
        return false;
    }
    if (from.exists && filenames::sameFile(source.toLocalFile(), target.toLocalFile())) {
        return false;
    }
    if (there.folder) {
        // Merges the two folders.
        return from.folder || options.testFlag(KIO::RenameDialog_SourceIsDirectory);
    }
    if (from.folder || (!there.regular && !there.link)) {
        return false;
    }
    // KIO writes the new content to NAME.part first and would destroy a file
    // that already has this name.
    return !filenames::existsAt(target.toLocalFile() + ".part"_L1);
}

} // namespace

JobPrompter::JobPrompter(FileTask *task, QObject *parent)
    : KIO::AskUserActionInterface(parent)
    , m_task(task)
{
}

void JobPrompter::askUserRename(KJob *job, const QString & /*title*/, const QUrl &source, const QUrl &target,
                                KIO::RenameDialog_Options options, KIO::filesize_t sourceSize,
                                KIO::filesize_t targetSize, const QDateTime & /*sourceCreated*/,
                                const QDateTime & /*targetCreated*/, const QDateTime &sourceModified,
                                const QDateTime &targetModified)
{
    if (!m_task) {
        Q_EMIT askUserRenameResult(KIO::Result_Cancel, {}, job);
        return;
    }
    const Place from = lookAt(source);
    const Place there = lookAt(target);
    const QString targetPath = target.toLocalFile();
    const QString name = filenames::forDisplay(target.fileName());
    const QUrl folder = filenames::parentUrl(target);
    const QString folderName = filenames::forDisplay(folder.fileName().isEmpty() ? folder.path() : folder.fileName());
    // KIO only offers this for the files of one job.
    const bool kioCanSkip = options.testFlag(KIO::RenameDialog_Skip);

    JobQuestion question;
    question.kind = there.folder ? JobQuestion::Kind::FolderConflict : JobQuestion::Kind::FileConflict;
    question.canReplace = !m_task->wasReplaced(targetPath) && canReplace(source, target, from, there, options);
    question.canKeepBoth = !options.testFlag(KIO::RenameDialog_NoRename);
    question.canSkip = kioCanSkip || m_task->hasMoreSteps();
    question.canApplyToAll = options.testFlag(KIO::RenameDialog_MultipleItems) || m_task->hasMoreSteps();
    question.text = there.folder ? tr("“%1” already contains a folder named “%2”.").arg(folderName, name)
                                 : tr("“%1” already contains a file named “%2”.").arg(folderName, name);
    question.sourceDetails = details(sourceSize, sourceModified, from.folder);
    question.targetDetails = details(targetSize, targetModified, there.folder);

    // The reply can come within ask(), so it is passed on later. KIO does not
    // expect the answer before this function returns.
    m_task->ask(question, [this, guard = QPointer(this), job = QPointer(job), target, folder, targetPath,
                           kioCanSkip](FileTask::Answer answer) {
        if (!guard || !job) {
            return;
        }
        auto result = KIO::Result_Cancel;
        QUrl newUrl;
        switch (answer) {
        case FileTask::Answer::KeepBoth:
            result = KIO::Result_Rename;
            newUrl = filenames::childUrl(folder, filenames::freeName(folder, target.fileName()));
            break;
        case FileTask::Answer::Replace:
            result = KIO::Result_Overwrite;
            m_task->noteReplaced(targetPath);
            break;
        case FileTask::Answer::Skip:
            if (kioCanSkip) {
                result = KIO::Result_Skip;
            } else {
                m_task->skipStep();
            }
            break;
        case FileTask::Answer::Retry:
        case FileTask::Answer::Cancel:
            break;
        }
        QMetaObject::invokeMethod(
            this,
            [this, job, result, newUrl] {
                if (job) {
                    Q_EMIT askUserRenameResult(result, newUrl, job);
                }
            },
            Qt::QueuedConnection);
    });
}

void JobPrompter::askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText)
{
    if (!m_task) {
        Q_EMIT askUserSkipResult(KIO::Result_Cancel, job);
        return;
    }
    const bool invalidCharacters = options.testFlag(KIO::SkipDialog_Replace_Invalid_Chars);
    JobQuestion question;
    question.kind = JobQuestion::Kind::Error;
    question.text = filenames::forDisplay(errorText);
    question.canSkip = true;
    question.canRetry = !invalidCharacters && !options.testFlag(KIO::SkipDialog_Hide_Retry);
    question.canApplyToAll = options.testFlag(KIO::SkipDialog_MultipleItems);

    m_task->ask(question, [this, guard = QPointer(this), job = QPointer(job)](FileTask::Answer answer) {
        if (!guard || !job) {
            return;
        }
        const auto result = answer == FileTask::Answer::Skip    ? KIO::Result_Skip
                            : answer == FileTask::Answer::Retry ? KIO::Result_Retry
                                                                : KIO::Result_Cancel;
        QMetaObject::invokeMethod(
            this,
            [this, job, result] {
                if (job) {
                    Q_EMIT askUserSkipResult(result, job);
                }
            },
            Qt::QueuedConnection);
    });
}

void JobPrompter::askUserDelete(const QList<QUrl> &urls, DeletionType deletionType,
                                ConfirmationType /*confirmationType*/, QWidget *parent)
{
    Q_EMIT askUserDeleteResult(false, urls, deletionType, parent);
}

void JobPrompter::requestUserMessageBox(MessageDialogType /*type*/, const QString & /*text*/, const QString & /*title*/,
                                        const QString & /*primaryActionText*/, const QString & /*secondaryActionText*/,
                                        const QString & /*primaryActionIconName*/,
                                        const QString & /*secondaryActionIconName*/,
                                        const QString & /*dontAskAgainName*/, const QString & /*details*/,
                                        QWidget * /*parent*/)
{
    Q_EMIT messageBoxResult(0);
}

void JobPrompter::askIgnoreSslErrors(const QVariantMap & /*sslErrorData*/, QWidget * /*parent*/)
{
    Q_EMIT askIgnoreSslErrorsResult(0);
}
