#pragma once

#include <KIO/AskUserActionInterface>

#include <QPointer>

class FileTask;

/// Passes the questions of a KIO job on to its FileTask. KIO finds it as a child
/// of the job's UI delegate. Without it a job would stop at the first conflict.
class JobPrompter : public KIO::AskUserActionInterface
{
    Q_OBJECT

public:
    JobPrompter(FileTask *task, QObject *parent);

    void askUserRename(KJob *job, const QString &title, const QUrl &source, const QUrl &target,
                       KIO::RenameDialog_Options options, KIO::filesize_t sourceSize, KIO::filesize_t targetSize,
                       const QDateTime &sourceCreated, const QDateTime &targetCreated, const QDateTime &sourceModified,
                       const QDateTime &targetModified) override;
    void askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText) override;

    // NEXUS Files asks these itself before it starts a job, so the answer to a
    // job that asks anyway is no.
    void askUserDelete(const QList<QUrl> &urls, DeletionType deletionType, ConfirmationType confirmationType,
                       QWidget *parent) override;
    void requestUserMessageBox(MessageDialogType type, const QString &text, const QString &title,
                               const QString &primaryActionText, const QString &secondaryActionText,
                               const QString &primaryActionIconName, const QString &secondaryActionIconName,
                               const QString &dontAskAgainName, const QString &details, QWidget *parent) override;
    void askIgnoreSslErrors(const QVariantMap &sslErrorData, QWidget *parent) override;

private:
    QPointer<FileTask> m_task;
};
