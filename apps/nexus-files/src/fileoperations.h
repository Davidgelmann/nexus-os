#pragma once

#include "filetask.h"

#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantMap>

#include <functional>
#include <utility>
#include <vector>

/// Everything that changes files. Each operation runs as a FileTask in the
/// background. Nothing is overwritten without an answer from the user.
class FileOperations : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// FileTask objects, oldest first.
    Q_PROPERTY(QObjectList tasks READ taskObjects NOTIFY tasksChanged)
    /// The oldest open question, or an empty map: conflict, folder, text,
    /// sourceDetails, targetDetails, canReplace, canKeepBoth, canSkip,
    /// canRetry and canApplyToAll.
    Q_PROPERTY(QVariantMap question READ question NOTIFY questionChanged)
    /// Name of the action that undo() takes back, or empty.
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)

public:
    using QObject::QObject;

    [[nodiscard]] QList<FileTask *> tasks() const { return m_tasks; }
    [[nodiscard]] QObjectList taskObjects() const { return {m_tasks.cbegin(), m_tasks.cend()}; }
    [[nodiscard]] QVariantMap question() const;
    [[nodiscard]] QString undoText() const;

    Q_INVOKABLE void answer(FileTask::Answer answer, bool applyToAll);

    Q_INVOKABLE void copy(const QList<QUrl> &urls, const QUrl &folder);
    Q_INVOKABLE void move(const QList<QUrl> &urls, const QUrl &folder);
    Q_INVOKABLE void moveToTrash(const QList<QUrl> &urls);
    /// The caller asks for confirmation first.
    Q_INVOKABLE void deletePermanently(const QList<QUrl> &urls);
    Q_INVOKABLE void emptyTrash();
    /// Puts items of the trash back where they came from.
    Q_INVOKABLE void restore(const QList<QUrl> &trashUrls);
    Q_INVOKABLE void createFolder(const QUrl &parent, const QString &name);
    Q_INVOKABLE void rename(const QUrl &url, const QString &name);
    /// Takes the last operation back. Copies go to the trash, not away.
    Q_INVOKABLE void undo();

    [[nodiscard]] Q_INVOKABLE QString problemWithName(const QUrl &folder, const QString &name,
                                                      const QString &current) const;

Q_SIGNALS:
    void tasksChanged();
    void questionChanged();
    void undoChanged();
    void failed(const QString &message);
    /// New files and folders, or files with a new name, to be selected.
    void created(const QList<QUrl> &urls);
    void movedToTrash(int count);
    /// Every item arrived, so a cut in the clipboard is used up.
    void moved(const QList<QUrl> &urls);

private:
    enum class UndoKind {
        Copy,
        Move,
        Rename,
        Trash,
        Create
    };
    struct UndoEntry {
        UndoKind kind;
        std::vector<std::pair<QUrl, QUrl>> items;
    };

    FileTask *addTask(const QString &title);
    void run(FileTask *task, const std::function<void(const FileTask &)> &done = {});
    void remember(UndoKind kind, const std::vector<std::pair<QUrl, QUrl>> &items);
    void transfer(const QList<QUrl> &urls, const QUrl &folder, bool moving);
    static void addRestoreStep(FileTask *task, const QUrl &trashUrl);
    FileTask *askingTask() const;

    QList<FileTask *> m_tasks;
    std::vector<UndoEntry> m_undo;
};
