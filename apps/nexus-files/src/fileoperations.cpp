#include "fileoperations.h"

#include "filenames.h"

#include <KDirWatch>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/EmptyTrashJob>
#include <KIO/MkdirJob>
#include <KIO/RestoreJob>
#include <KIO/SimpleJob>
#include <KIO/StatJob>

#include <QFileInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

constexpr std::size_t MaximumUndo = 20;

/// Records what the job does with the given sources, but not with the files
/// inside them.
void recordItems(KIO::CopyJob *job, FileTask *task, const QList<QUrl> &sources)
{
    QObject::connect(job, &KIO::CopyJob::copyingDone, task,
                     [task, sources](KIO::Job * /*job*/, const QUrl &from, const QUrl &to) {
                         if (sources.contains(filenames::cleaned(from))) {
                             task->record(filenames::cleaned(from), filenames::cleaned(to));
                         }
                     });
    QObject::connect(job, &KIO::CopyJob::copyingLinkDone, task,
                     [task, sources](KIO::Job * /*job*/, const QUrl &from, const QString & /*target*/, const QUrl &to) {
                         if (sources.contains(filenames::cleaned(from))) {
                             task->record(filenames::cleaned(from), filenames::cleaned(to));
                         }
                     });
}

QList<QUrl> targets(const std::vector<std::pair<QUrl, QUrl>> &items)
{
    QList<QUrl> urls;
    for (const auto &[from, to] : items) {
        urls += to;
    }
    return urls;
}

} // namespace

QVariantMap FileOperations::question() const
{
    const FileTask *task = askingTask();
    if (task == nullptr || !task->question().has_value()) {
        return {};
    }
    const JobQuestion question = task->question().value();
    return {{u"conflict"_s, question.kind != JobQuestion::Kind::Error},
            {u"folder"_s, question.kind == JobQuestion::Kind::FolderConflict},
            {u"text"_s, question.text},
            {u"sourceDetails"_s, question.sourceDetails},
            {u"targetDetails"_s, question.targetDetails},
            {u"canReplace"_s, question.canReplace},
            {u"canKeepBoth"_s, question.canKeepBoth},
            {u"canSkip"_s, question.canSkip},
            {u"canRetry"_s, question.canRetry},
            {u"canApplyToAll"_s, question.canApplyToAll}};
}

FileTask *FileOperations::askingTask() const
{
    const auto task = std::find_if(m_tasks.cbegin(), m_tasks.cend(),
                                   [](const FileTask *candidate) { return candidate->question().has_value(); });
    return task == m_tasks.cend() ? nullptr : *task;
}

void FileOperations::answer(FileTask::Answer answer, bool applyToAll)
{
    if (FileTask *task = askingTask()) {
        task->answer(answer, applyToAll);
    }
}

QString FileOperations::undoText() const
{
    if (m_undo.empty()) {
        return {};
    }
    switch (m_undo.back().kind) {
    case UndoKind::Copy:
        return tr("Undo copy");
    case UndoKind::Move:
        return tr("Undo move");
    case UndoKind::Rename:
        return tr("Undo rename");
    case UndoKind::Trash:
        return tr("Undo move to trash");
    case UndoKind::Create:
        return tr("Undo new folder");
    }
    return {};
}

FileTask *FileOperations::addTask(const QString &title)
{
    auto *task = new FileTask(title, this);
    m_tasks += task;
    connect(task, &FileTask::questionChanged, this, &FileOperations::questionChanged);
    return task;
}

void FileOperations::run(FileTask *task, const std::function<void(const FileTask &)> &done)
{
    connect(task, &FileTask::finished, this, [this, task, done] {
        m_tasks.removeOne(task);
        Q_EMIT tasksChanged();
        if (done) {
            done(*task);
        }
        if (task->outcome() == FileTask::Outcome::Failed) {
            Q_EMIT failed(task->errorText());
        }
    });
    Q_EMIT tasksChanged();
    task->start();
}

void FileOperations::remember(UndoKind kind, const std::vector<std::pair<QUrl, QUrl>> &items)
{
    if (items.empty()) {
        return;
    }
    if (m_undo.size() == MaximumUndo) {
        m_undo.erase(m_undo.begin());
    }
    m_undo.push_back({.kind = kind, .items = items});
    Q_EMIT undoChanged();
}

void FileOperations::copy(const QList<QUrl> &urls, const QUrl &folder)
{
    transfer(urls, folder, false);
}

void FileOperations::move(const QList<QUrl> &urls, const QUrl &folder)
{
    transfer(urls, folder, true);
}

void FileOperations::transfer(const QList<QUrl> &urls, const QUrl &folder, bool moving)
{
    if (urls.isEmpty()) {
        return;
    }
    const QList<QUrl> sources = filenames::itemsToChange(urls);
    const QUrl target = filenames::cleaned(folder);
    if (sources.isEmpty() || !filenames::isSupported(target)) {
        Q_EMIT failed(tr("Only files on this computer can be copied or moved here."));
        return;
    }
    if (!target.isLocalFile()) {
        Q_EMIT failed(tr("Files cannot be pasted into the trash. Use “Move to trash” instead."));
        return;
    }
    // KIO would give the file the name of the missing folder.
    if (!QFileInfo(target.toLocalFile()).isDir()) {
        Q_EMIT failed(tr("The folder “%1” no longer exists.").arg(filenames::forDisplay(target.fileName())));
        return;
    }
    QList<QUrl> here;
    QList<QUrl> elsewhere;
    for (const QUrl &source : sources) {
        if (filenames::isInside(target, source)) {
            const QString name = filenames::forDisplay(source.fileName());
            Q_EMIT failed(moving ? tr("The folder “%1” cannot be moved into itself.").arg(name)
                                 : tr("The folder “%1” cannot be copied into itself.").arg(name));
            return;
        }
        (filenames::parentUrl(source) == target ? here : elsewhere) += source;
    }
    // Moving a file to where it is changes nothing.
    if (moving && elsewhere.isEmpty()) {
        return;
    }

    const int count = static_cast<int>(moving ? elsewhere.size() : sources.size());
    FileTask *task = addTask(moving ? tr("Moving %1").arg(filenames::itemsText(count))
                                    : tr("Copying %1").arg(filenames::itemsText(count)));
    if (!elsewhere.isEmpty()) {
        task->addStep([task, elsewhere, target, moving] {
            KIO::CopyJob *job = moving ? KIO::move(elsewhere, target, KIO::HideProgressInfo)
                                       : KIO::copy(elsewhere, target, KIO::HideProgressInfo);
            recordItems(job, task, elsewhere);
            return job;
        });
    }
    if (!moving && !here.isEmpty()) {
        task->addStep([task, here, target] {
            KIO::CopyJob *job = KIO::copy(here, target, KIO::HideProgressInfo);
            job->setAutoRename(true);
            recordItems(job, task, here);
            return job;
        });
    }
    run(task, [this, moving, elsewhere](const FileTask &finished) {
        const bool complete = finished.outcome() == FileTask::Outcome::Done;
        if (moving && !complete) {
            // KIO stops watching these folders and forgets them when killed.
            for (const QUrl &source : elsewhere) {
                KDirWatch::self()->restartDirScan(filenames::parentUrl(source).toLocalFile());
            }
        }
        // What was there before is gone after a replacement, and a folder that
        // moved only in part is in two places. Neither can be taken back.
        if (!finished.replacedAnything() && (complete || !moving)) {
            remember(moving ? UndoKind::Move : UndoKind::Copy, finished.records());
        }
        if (complete && moving) {
            Q_EMIT moved(elsewhere);
        }
        if (!finished.records().empty()) {
            Q_EMIT created(targets(finished.records()));
        }
    });
}

void FileOperations::moveToTrash(const QList<QUrl> &urls)
{
    const QList<QUrl> sources = filenames::itemsToChange(urls);
    if (sources.isEmpty() || std::any_of(sources.cbegin(), sources.cend(), filenames::isTrash)) {
        return;
    }
    const int count = static_cast<int>(sources.size());
    FileTask *task = addTask(tr("Moving %1 to the trash").arg(filenames::itemsText(count)));
    task->addStep([this, task, sources] {
        KIO::CopyJob *job = KIO::trash(sources, KIO::HideProgressInfo);
        connect(job, &KJob::result, task, [task, job, sources] {
            // The trash gives every item a new name and tells it this way.
            const KIO::MetaData information = job->metaData();
            for (const QUrl &source : sources) {
                const QString trashed = information.value("trashURL-"_L1 + source.path());
                if (!trashed.isEmpty()) {
                    task->record(source, QUrl(trashed));
                }
            }
        });
        return job;
    });
    run(task, [this](const FileTask &finished) {
        remember(UndoKind::Trash, finished.records());
        if (!finished.records().empty()) {
            Q_EMIT movedToTrash(static_cast<int>(finished.records().size()));
        }
    });
}

void FileOperations::deletePermanently(const QList<QUrl> &urls)
{
    const QList<QUrl> sources = filenames::itemsToChange(urls);
    if (sources.isEmpty()) {
        return;
    }
    FileTask *task = addTask(tr("Deleting %1").arg(filenames::itemsText(static_cast<int>(sources.size()))));
    task->addStep([sources] { return KIO::del(sources, KIO::HideProgressInfo); });
    run(task);
}

void FileOperations::emptyTrash()
{
    FileTask *task = addTask(tr("Emptying the trash"));
    task->addStep([] { return KIO::emptyTrash(); });
    run(task);
}

void FileOperations::restore(const QList<QUrl> &trashUrls)
{
    const QList<QUrl> sources = filenames::itemsToChange(trashUrls);
    // Only whole items know where they came from, not the files inside them.
    if (sources.isEmpty() || !std::all_of(sources.cbegin(), sources.cend(), [](const QUrl &url) {
            return filenames::isTrash(url) && filenames::parentUrl(url).path() == "/"_L1;
        })) {
        return;
    }
    FileTask *task = addTask(tr("Restoring %1").arg(filenames::itemsText(static_cast<int>(sources.size()))));
    task->setContinueAfterError(true);
    for (const QUrl &source : sources) {
        addRestoreStep(task, source);
    }
    run(task);
}

void FileOperations::addRestoreStep(FileTask *task, const QUrl &trashUrl)
{
    task->addStep([task, trashUrl] {
        KIO::StatJob *lookup = KIO::stat(trashUrl, KIO::HideProgressInfo);
        connect(lookup, &KJob::result, task, [task, lookup, trashUrl] {
            const QString path = lookup->statResult().stringValue(KIO::UDSEntry::UDS_EXTRA);
            if (lookup->error() != KJob::NoError || path.isEmpty()) {
                return;
            }
            task->addNextStep([trashUrl, path]() -> KJob * {
                if (!filenames::existsAt(path)) {
                    return KIO::restoreFromTrash({trashUrl}, KIO::HideProgressInfo);
                }
                QUrl target = QUrl::fromLocalFile(path);
                // The trash does not see a link that leads nowhere and would
                // replace it without a question.
                if (!QFileInfo::exists(path)) {
                    const QUrl folder = filenames::parentUrl(target);
                    target = filenames::childUrl(folder, filenames::freeName(folder, target.fileName()));
                }
                return KIO::moveAs(trashUrl, target, KIO::HideProgressInfo);
            });
        });
        return lookup;
    });
}

QString FileOperations::problemWithName(const QUrl &folder, const QString &name, const QString &current) const
{
    return filenames::problemWithName(folder, name, current);
}

void FileOperations::createFolder(const QUrl &parent, const QString &name)
{
    const QUrl folder = filenames::cleaned(parent);
    const QString problem =
        folder.isLocalFile() ? problemWithName(folder, name, {}) : tr("Folders cannot be created here.");
    if (!problem.isEmpty()) {
        Q_EMIT failed(problem);
        return;
    }
    const QUrl url = filenames::childUrl(folder, name);
    FileTask *task = addTask(tr("Creating a folder"));
    task->addStep([url] { return KIO::mkdir(url); });
    run(task, [this, url](const FileTask &finished) {
        if (finished.outcome() == FileTask::Outcome::Done) {
            remember(UndoKind::Create, {{{}, url}});
            Q_EMIT created({url});
        }
    });
}

void FileOperations::rename(const QUrl &url, const QString &name)
{
    const QUrl source = filenames::cleaned(url);
    const QUrl folder = filenames::parentUrl(source);
    if (name == source.fileName()) {
        return;
    }
    const QString problem = source.isLocalFile() ? problemWithName(folder, name, source.fileName())
                                                 : tr("Items in the trash cannot be renamed.");
    if (!problem.isEmpty()) {
        Q_EMIT failed(problem);
        return;
    }
    const QUrl target = filenames::childUrl(folder, name);
    FileTask *task = addTask(tr("Renaming"));
    task->addStep([source, target] { return KIO::rename(source, target, KIO::HideProgressInfo); });
    run(task, [this, source, target](const FileTask &finished) {
        if (finished.outcome() == FileTask::Outcome::Done) {
            remember(UndoKind::Rename, {{source, target}});
            Q_EMIT created({target});
        }
    });
}

void FileOperations::undo()
{
    if (m_undo.empty()) {
        return;
    }
    const UndoEntry entry = std::move(m_undo.back());
    m_undo.pop_back();
    Q_EMIT undoChanged();

    FileTask *task = addTask(tr("Undoing"));
    task->setContinueAfterError(true);
    switch (entry.kind) {
    case UndoKind::Copy:
        task->addStep([urls = targets(entry.items)] { return KIO::trash(urls, KIO::HideProgressInfo); });
        break;
    case UndoKind::Move:
        for (const auto &[from, to] : entry.items) {
            task->addStep([from, to] { return KIO::moveAs(to, from, KIO::HideProgressInfo); });
        }
        break;
    case UndoKind::Rename:
        for (const auto &[from, to] : entry.items) {
            task->addStep([from, to] { return KIO::rename(to, from, KIO::HideProgressInfo); });
        }
        break;
    case UndoKind::Trash:
        for (const auto &[from, to] : entry.items) {
            addRestoreStep(task, to);
        }
        break;
    case UndoKind::Create:
        for (const auto &[from, to] : entry.items) {
            // Fails when something was put into the folder since.
            task->addStep([to] { return KIO::rmdir(to); });
        }
        break;
    }
    run(task);
}
