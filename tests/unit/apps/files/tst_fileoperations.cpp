#include "apptest.h"
#include "filestest.h"

#include <QSignalSpy>
#include <QStorageInfo>

#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace filestest;
using Answer = FileTask::Answer;

/// Copy, move, trash, restore, rename and delete on files in a temporary
/// folder. The most important property is that nothing is lost without an
/// answer from the user.
class TestFileOperations : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_bus.isRunning());
        // Without a home of its own this test would use the real trash.
        QVERIFY(m_home.path().startsWith(QDir::tempPath()));
        QCOMPARE(QDir::homePath(), m_home.path());
    }

    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>(m_home.path() + "/work-XXXXXX"_L1);
        QVERIFY(m_folder->isValid());
        QVERIFY(QDir(m_folder->path()).mkpath(u"from"_s));
        QVERIFY(QDir(m_folder->path()).mkpath(u"to"_s));
        m_operations = std::make_unique<FileOperations>();
        m_failures = std::make_unique<QSignalSpy>(m_operations.get(), &FileOperations::failed);
    }

    void cleanup() { QTRY_VERIFY(m_operations->tasks().isEmpty()); }

    void copies()
    {
        write(path(u"from/a.txt"_s), "one");
        write(path(u"from/folder/deep/b.txt"_s), "two");
        start(false, {u"a.txt"_s, u"folder"_s});
        finish();
        QCOMPARE(read(path(u"to/a.txt"_s)), "one");
        QCOMPARE(read(path(u"to/folder/deep/b.txt"_s)), "two");
        QCOMPARE(read(path(u"from/a.txt"_s)), "one");
        QCOMPARE(m_failures->count(), 0);
        QCOMPARE(m_operations->undoText(), "Undo copy");

        m_operations->undo();
        finish();
        QCOMPARE(names(path(u"to"_s)), QStringList());
        QCOMPARE(read(path(u"from/folder/deep/b.txt"_s)), "two");
    }

    void moves()
    {
        write(path(u"from/a.txt"_s), "one");
        write(path(u"from/folder/b.txt"_s), "two");
        const QSignalSpy moved(m_operations.get(), &FileOperations::moved);
        start(true, {u"a.txt"_s, u"folder"_s});
        finish();
        QCOMPARE(moved.count(), 1);
        QCOMPARE(names(path(u"from"_s)), QStringList());
        QCOMPARE(read(path(u"to/a.txt"_s)), "one");
        QCOMPARE(read(path(u"to/folder/b.txt"_s)), "two");

        m_operations->undo();
        finish();
        QCOMPARE(names(path(u"to"_s)), QStringList());
        QCOMPARE(read(path(u"from/a.txt"_s)), "one");
        QCOMPARE(read(path(u"from/folder/b.txt"_s)), "two");
    }

    void oddNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("newline") << u"two\nlines.txt"_s;
        QTest::newRow("dash") << u"-n"_s;
        QTest::newRow("percent") << u"100%25 %2F %.txt"_s;
        QTest::newRow("address") << u"a?b#c&d=e.txt"_s;
        QTest::newRow("quotes") << u"it's \"q\" $HOME `y`;&|.txt"_s;
        QTest::newRow("spaces") << u"  spaces  "_s;
        QTest::newRow("backslash") << u"a\\b\\n.txt"_s;
        QTest::newRow("unicode") << u"Größe 日本.txt"_s;
        QTest::newRow("dots") << u"...hidden"_s;
        QTest::newRow("colon") << u"file:x"_s;
    }

    void oddNames()
    {
        QFETCH(QString, name);
        const QString source = path(u"from/"_s + name);
        write(source, "content");
        start(false, {name});
        finish();
        QCOMPARE(names(path(u"to"_s)), QStringList{name});
        QCOMPARE(read(path(u"to/"_s + name)), "content");

        m_operations->moveToTrash({url(source)});
        finish();
        QCOMPARE(names(path(u"from"_s)), QStringList());
        m_operations->undo();
        finish();
        QCOMPARE(read(source), "content");

        m_operations->rename(url(source), u"plain"_s);
        finish();
        m_operations->rename(url(path(u"from/plain"_s)), name);
        finish();
        QCOMPARE(names(path(u"from"_s)), QStringList{name});

        m_operations->deletePermanently({url(source)});
        finish();
        QCOMPARE(names(path(u"from"_s)), QStringList());
        QCOMPARE(names(path(u"to"_s)), QStringList{name});
        QCOMPARE(m_failures->count(), 0);
    }

    void conflictAsksAndKeepsBoth()
    {
        write(path(u"from/a.txt"_s), "new");
        write(path(u"to/a.txt"_s), "old");
        start(false, {u"a.txt"_s});
        waitForQuestion();
        QCOMPARE(read(path(u"to/a.txt"_s)), "old");
        QVERIFY(question(u"canReplace"_s));
        QVERIFY(question(u"canKeepBoth"_s));
        QVERIFY(!m_operations->question().value(u"sourceDetails"_s).toString().isEmpty());
        m_operations->answer(Answer::KeepBoth, false);
        finish();
        QCOMPARE(read(path(u"to/a.txt"_s)), "old");
        QCOMPARE(read(path(u"to/a (1).txt"_s)), "new");
    }

    void conflictReplaces()
    {
        write(path(u"from/a.txt"_s), "new");
        write(path(u"to/a.txt"_s), "old");
        start(false, {u"a.txt"_s});
        waitForQuestion();
        m_operations->answer(Answer::Replace, false);
        finish();
        QCOMPARE(names(path(u"to"_s)), QStringList{u"a.txt"_s});
        QCOMPARE(read(path(u"to/a.txt"_s)), "new");
        // The old file is gone, so there is nothing to go back to.
        QCOMPARE(m_operations->undoText(), "");
    }

    void conflictCancels()
    {
        write(path(u"from/a.txt"_s), "new");
        write(path(u"to/a.txt"_s), "old");
        const QSignalSpy moved(m_operations.get(), &FileOperations::moved);
        start(true, {u"a.txt"_s});
        waitForQuestion();
        m_operations->answer(Answer::Cancel, false);
        finish();
        QCOMPARE(read(path(u"to/a.txt"_s)), "old");
        QCOMPARE(read(path(u"from/a.txt"_s)), "new");
        QCOMPARE(moved.count(), 0);
        QCOMPARE(m_failures->count(), 0);
    }

    void conflictForAll_data() { copyAndMove(); }

    void conflictForAll()
    {
        QFETCH(bool, moving);
        for (const QString &name : {u"a"_s, u"b"_s, u"c"_s, u"d"_s}) {
            write(path(u"from/"_s + name), "new " + name.toLatin1());
            write(path(u"to/"_s + name), "old " + name.toLatin1());
        }
        start(moving, {u"a"_s, u"b"_s, u"c"_s, u"d"_s});
        // One answer for one file, the next one for the rest.
        waitForQuestion();
        QVERIFY(question(u"canApplyToAll"_s));
        m_operations->answer(Answer::Skip, false);
        waitForQuestion();
        m_operations->answer(Answer::Replace, true);
        finish();
        QCOMPARE(read(path(u"to/a"_s)), "old a");
        QCOMPARE(read(path(u"from/a"_s)), "new a");
        for (const QString &name : {u"b"_s, u"c"_s, u"d"_s}) {
            QCOMPARE(read(path(u"to/"_s + name)), "new " + name.toLatin1());
            QCOMPARE(read(path(u"from/"_s + name)), moving ? QByteArray("<missing>") : "new " + name.toLatin1());
        }
    }

    void foldersMergeWithoutLoss_data() { copyAndMove(); }

    void foldersMergeWithoutLoss()
    {
        QFETCH(bool, moving);
        write(path(u"from/box/same"_s), "new");
        write(path(u"from/box/only-new"_s), "n");
        write(path(u"to/box/same"_s), "old");
        write(path(u"to/box/only-old"_s), "o");
        start(moving, {u"box"_s});
        waitForQuestion();
        QVERIFY(question(u"folder"_s));
        m_operations->answer(Answer::Replace, false);
        // Merging folders is not a yes to replacing the files in them.
        waitForQuestion();
        QVERIFY(!question(u"folder"_s));
        QCOMPARE(read(path(u"to/box/same"_s)), "old");
        m_operations->answer(Answer::Skip, false);
        finish();
        QCOMPARE(read(path(u"to/box/same"_s)), "old");
        QCOMPARE(read(path(u"to/box/only-old"_s)), "o");
        QCOMPARE(read(path(u"to/box/only-new"_s)), "n");
        QCOMPARE(read(path(u"from/box/same"_s)), "new");
        QCOMPARE(read(path(u"from/box/only-new"_s)), moving ? "<missing>" : "n");
    }

    void skippedFolderDoesNotSkipOthers()
    {
        write(path(u"from/box/file"_s), "1");
        write(path(u"from/boxes/file"_s), "2");
        write(path(u"to/box/file"_s), "old");
        start(false, {u"box"_s, u"boxes"_s});
        waitForQuestion();
        m_operations->answer(Answer::Skip, false);
        finish();
        QCOMPARE(read(path(u"to/box/file"_s)), "old");
        QCOMPARE(read(path(u"to/boxes/file"_s)), "2");
    }

    void folderNeverReplacesFile()
    {
        write(path(u"from/thing/inside"_s), "folder");
        write(path(u"to/thing"_s), "file");
        start(false, {u"thing"_s});
        waitForQuestion();
        QVERIFY(!question(u"canReplace"_s));
        m_operations->answer(Answer::Replace, false);
        QVERIFY(!m_operations->question().isEmpty());
        m_operations->answer(Answer::KeepBoth, false);
        finish();
        QCOMPARE(read(path(u"to/thing"_s)), "file");
        QCOMPARE(read(path(u"to/thing (1)/inside"_s)), "folder");
    }

    void fileNeverReplacesFolder_data() { copyAndMove(); }

    void fileNeverReplacesFolder()
    {
        QFETCH(bool, moving);
        write(path(u"from/thing"_s), "file");
        write(path(u"to/thing/inside"_s), "folder");
        start(moving, {u"thing"_s});
        waitForQuestion();
        QVERIFY(!question(u"canReplace"_s));
        m_operations->answer(Answer::Cancel, false);
        finish();
        QCOMPARE(read(path(u"from/thing"_s)), "file");
        QCOMPARE(read(path(u"to/thing/inside"_s)), "folder");
    }

    /// KIO writes to NAME.part before it replaces NAME.
    void unrelatedPartFileSurvives()
    {
        write(path(u"from/a"_s), "new");
        write(path(u"to/a"_s), "old");
        write(path(u"to/a.part"_s), "unrelated");
        start(false, {u"a"_s});
        waitForQuestion();
        QVERIFY(!question(u"canReplace"_s));
        m_operations->answer(Answer::KeepBoth, false);
        finish();
        QCOMPARE(read(path(u"to/a"_s)), "old");
        QCOMPARE(read(path(u"to/a.part"_s)), "unrelated");
        QCOMPARE(read(path(u"to/a (1)"_s)), "new");
    }

    void copyIntoSameFolderDuplicates()
    {
        write(path(u"from/a.txt"_s), "one");
        write(path(u"from/box/b"_s), "two");
        m_operations->copy({url(path(u"from/a.txt"_s)), url(path(u"from/box"_s))}, url(path(u"from"_s)));
        finish();
        QCOMPARE(names(path(u"from"_s)), (QStringList{u"a (1).txt"_s, u"a.txt"_s, u"box"_s, u"box (1)"_s}));
        QCOMPARE(read(path(u"from/a (1).txt"_s)), "one");
        QCOMPARE(read(path(u"from/box (1)/b"_s)), "two");
    }

    void moveIntoSameFolderChangesNothing()
    {
        write(path(u"from/a.txt"_s), "one");
        m_operations->move({url(path(u"from/a.txt"_s))}, url(path(u"from"_s)));
        QVERIFY(m_operations->tasks().isEmpty());
        QCOMPARE(names(path(u"from"_s)), QStringList{u"a.txt"_s});
    }

    void folderNotIntoItself_data() { copyAndMove(); }

    void folderNotIntoItself()
    {
        QFETCH(bool, moving);
        write(path(u"from/box/inner/file"_s), "x");
        QVERIFY(QFile::link(path(u"from/box/inner"_s), path(u"shortcut"_s)));
        const QList<QUrl> sources{url(path(u"from/box"_s))};
        for (const QString &target : {u"from/box"_s, u"from/box/inner"_s, u"shortcut"_s}) {
            if (moving) {
                m_operations->move(sources, url(path(target)));
            } else {
                m_operations->copy(sources, url(path(target)));
            }
            finish();
        }
        QCOMPARE(m_failures->count(), 3);
        QCOMPARE(names(path(u"from/box"_s)), QStringList{u"inner"_s});
        QCOMPARE(names(path(u"from/box/inner"_s)), QStringList{u"file"_s});
    }

    void linksStayLinks()
    {
        write(path(u"target/file"_s), "keep");
        QVERIFY(QFile::link(path(u"target"_s), path(u"from/to-folder"_s)));
        QVERIFY(QFile::link(path(u"target/file"_s), path(u"from/to-file"_s)));
        QVERIFY(QFile::link(u"nowhere"_s, path(u"from/broken"_s)));
        start(false, {u"to-folder"_s, u"to-file"_s, u"broken"_s});
        finish();
        QVERIFY(QFileInfo(path(u"to/to-folder"_s)).isSymLink());
        QVERIFY(QFileInfo(path(u"to/to-file"_s)).isSymLink());
        QVERIFY(QFileInfo(path(u"to/broken"_s)).isSymLink());

        // With a slash at the end, as a careless caller could name it.
        m_operations->deletePermanently({QUrl(url(path(u"to/to-folder"_s)).toString() + u'/')});
        finish();
        m_operations->deletePermanently({url(path(u"to/to-file"_s)), url(path(u"to/broken"_s))});
        finish();
        QCOMPARE(names(path(u"to"_s)), QStringList());
        QCOMPARE(read(path(u"target/file"_s)), "keep");

        m_operations->moveToTrash({url(path(u"from/to-folder"_s)), url(path(u"from/to-file"_s))});
        finish();
        QCOMPARE(names(path(u"from"_s)), QStringList{u"broken"_s});
        QCOMPARE(read(path(u"target/file"_s)), "keep");
        m_operations->emptyTrash();
        finish();
        QCOMPARE(names(m_home.path() + "/data/Trash/files"_L1), QStringList());
        QCOMPARE(read(path(u"target/file"_s)), "keep");
        QCOMPARE(m_failures->count(), 0);
    }

    void deletingFolderWithLinksKeepsTargets()
    {
        write(path(u"target/file"_s), "keep");
        write(path(u"from/box/own"_s), "gone");
        QVERIFY(QFile::link(path(u"target"_s), path(u"from/box/link"_s)));
        m_operations->deletePermanently({url(path(u"from/box"_s))});
        finish();
        QCOMPARE(names(path(u"from"_s)), QStringList());
        QCOMPARE(read(path(u"target/file"_s)), "keep");
    }

    void replacingLinkKeepsItsTarget()
    {
        write(path(u"target"_s), "keep");
        write(path(u"from/a"_s), "new");
        QVERIFY(QFile::link(path(u"target"_s), path(u"to/a"_s)));
        start(false, {u"a"_s});
        waitForQuestion();
        m_operations->answer(Answer::Replace, false);
        finish();
        QCOMPARE(read(path(u"target"_s)), "keep");
        QCOMPARE(read(path(u"to/a"_s)), "new");
        QVERIFY(!QFileInfo(path(u"to/a"_s)).isSymLink());
    }

    void sameFileUnderTwoNamesIsNotReplaced()
    {
        write(path(u"from/a"_s), "one");
        const QByteArray first = QFile::encodeName(path(u"from/a"_s));
        const QByteArray second = QFile::encodeName(path(u"to/a"_s));
        QCOMPARE(::link(first.constData(), second.constData()), 0);
        start(false, {u"a"_s});
        waitForQuestion();
        QVERIFY(!question(u"canReplace"_s));
        m_operations->answer(Answer::Cancel, false);
        finish();
        QCOMPARE(read(path(u"from/a"_s)), "one");
    }

    void trashAndRestore()
    {
        write(path(u"from/a.txt"_s), "one");
        write(path(u"from/box/b"_s), "two");
        const QSignalSpy trashed(m_operations.get(), &FileOperations::movedToTrash);
        m_operations->moveToTrash({url(path(u"from/a.txt"_s)), url(path(u"from/box"_s))});
        finish();
        QCOMPARE(trashed.count(), 1);
        QCOMPARE(trashed.constFirst().constFirst().toInt(), 2);
        QCOMPARE(names(path(u"from"_s)), QStringList());
        QCOMPARE(m_operations->undoText(), "Undo move to trash");
        m_operations->undo();
        finish();
        QCOMPARE(read(path(u"from/a.txt"_s)), "one");
        QCOMPARE(read(path(u"from/box/b"_s)), "two");
        QCOMPARE(m_failures->count(), 0);
    }

    void restoreAsksWhenPlaceIsTaken_data()
    {
        QTest::addColumn<int>("answer");
        QTest::addColumn<QByteArray>("there");
        QTest::addColumn<QByteArray>("second");
        QTest::newRow("both") << static_cast<int>(Answer::KeepBoth) << QByteArray("newer") << QByteArray("older");
        QTest::newRow("replace") << static_cast<int>(Answer::Replace) << QByteArray("older") << QByteArray("<missing>");
        QTest::newRow("cancel") << static_cast<int>(Answer::Cancel) << QByteArray("newer") << QByteArray("<missing>");
    }

    void restoreAsksWhenPlaceIsTaken()
    {
        QFETCH(int, answer);
        QFETCH(QByteArray, there);
        QFETCH(QByteArray, second);
        write(path(u"from/a"_s), "older");
        m_operations->moveToTrash({url(path(u"from/a"_s))});
        finish();
        write(path(u"from/a"_s), "newer");
        m_operations->undo();
        waitForQuestion();
        QCOMPARE(read(path(u"from/a"_s)), "newer");
        m_operations->answer(static_cast<Answer>(answer), false);
        finish();
        QCOMPARE(read(path(u"from/a"_s)), there);
        QCOMPARE(read(path(u"from/a (1)"_s)), second);
        QCOMPARE(m_failures->count(), 0);
    }

    void restoreSkipsOneAndGoesOn()
    {
        write(path(u"from/a"_s), "older");
        write(path(u"from/b"_s), "b");
        m_operations->moveToTrash({url(path(u"from/a"_s)), url(path(u"from/b"_s))});
        finish();
        write(path(u"from/a"_s), "newer");
        m_operations->undo();
        waitForQuestion();
        QVERIFY(question(u"canSkip"_s));
        m_operations->answer(Answer::Skip, false);
        finish();
        QCOMPARE(read(path(u"from/a"_s)), "newer");
        QCOMPARE(read(path(u"from/b"_s)), "b");
    }

    void restoreKeepsBrokenLink()
    {
        write(path(u"from/a"_s), "older");
        m_operations->moveToTrash({url(path(u"from/a"_s))});
        finish();
        QVERIFY(QFile::link(u"nowhere"_s, path(u"from/a"_s)));
        m_operations->undo();
        finish();
        QVERIFY(QFileInfo(path(u"from/a"_s)).isSymLink());
        QCOMPARE(read(path(u"from/a (1)"_s)), "older");
    }

    void restoreToMissingFolderKeepsItem()
    {
        write(path(u"from/box/precious"_s), "one");
        m_operations->moveToTrash({url(path(u"from/box/precious"_s))});
        finish();
        QVERIFY(QDir(path(u"from"_s)).rmdir(u"box"_s));
        m_operations->undo();
        finish();
        QCOMPARE(m_failures->count(), 1);
        QVERIFY(!m_failures->constFirst().constFirst().toString().isEmpty());
        QVERIFY(names(m_home.path() + "/data/Trash/files"_L1).contains(u"precious"_s));
    }

    void renameNeverOverwrites()
    {
        write(path(u"from/a"_s), "one");
        write(path(u"from/b"_s), "two");
        QVERIFY(QFile::link(u"nowhere"_s, path(u"from/broken"_s)));
        for (const QString &name : {u"b"_s, u"broken"_s, u""_s, u"."_s, u".."_s, u"x/y"_s, QString(300, u'n')}) {
            m_operations->rename(url(path(u"from/a"_s)), name);
            finish();
        }
        QCOMPARE(m_failures->count(), 7);
        QCOMPARE(names(path(u"from"_s)), (QStringList{u"a"_s, u"b"_s, u"broken"_s}));
        QCOMPARE(read(path(u"from/a"_s)), "one");
        QCOMPARE(read(path(u"from/b"_s)), "two");

        m_operations->rename(url(path(u"from/a"_s)), u"c"_s);
        finish();
        QCOMPARE(read(path(u"from/c"_s)), "one");
        m_operations->undo();
        finish();
        QCOMPARE(read(path(u"from/a"_s)), "one");
    }

    void renameUndoDoesNotOverwrite()
    {
        write(path(u"from/a"_s), "one");
        m_operations->rename(url(path(u"from/a"_s)), u"b"_s);
        finish();
        write(path(u"from/a"_s), "other");
        m_operations->undo();
        finish();
        QCOMPARE(m_failures->count(), 1);
        QCOMPARE(read(path(u"from/a"_s)), "other");
        QCOMPARE(read(path(u"from/b"_s)), "one");
    }

    void renameTellsCaseApart()
    {
        write(path(u"from/a"_s), "small");
        write(path(u"from/A"_s), "large");
        m_operations->rename(url(path(u"from/a"_s)), u"A"_s);
        finish();
        QCOMPARE(m_failures->count(), 1);
        QCOMPARE(read(path(u"from/a"_s)), "small");
        QCOMPARE(read(path(u"from/A"_s)), "large");
    }

    void createsFolder()
    {
        const QSignalSpy created(m_operations.get(), &FileOperations::created);
        m_operations->createFolder(url(path(u"to"_s)), u"100% new"_s);
        finish();
        QVERIFY(QFileInfo(path(u"to/100% new"_s)).isDir());
        QCOMPARE(created.count(), 1);

        // Undo must not take a folder that is in use by now.
        write(path(u"to/100% new/file"_s), "keep");
        m_operations->undo();
        finish();
        QCOMPARE(m_failures->count(), 1);
        QCOMPARE(read(path(u"to/100% new/file"_s)), "keep");
    }

    void missingTargetIsAnError()
    {
        write(path(u"from/a"_s), "one");
        m_operations->move({url(path(u"from/a"_s))}, url(path(u"to/not-there"_s)));
        QCOMPARE(m_failures->count(), 1);
        QCOMPARE(read(path(u"from/a"_s)), "one");
        QCOMPARE(names(path(u"to"_s)), QStringList());
    }

    void otherAddressesAreRefused()
    {
        m_operations->copy({QUrl(u"https://example.org/x"_s)}, url(path(u"to"_s)));
        QCOMPARE(m_failures->count(), 1);
        QVERIFY(m_operations->tasks().isEmpty());
    }

    /// A pipe cannot be copied, so the job asks what to do.
    void errorInsideFolderAsks()
    {
        write(path(u"from/box/z"_s), "two");
        QCOMPARE(::mkfifo(QFile::encodeName(path(u"from/box/a"_s)).constData(), 0600), 0);
        start(false, {u"box"_s});
        waitForQuestion();
        QVERIFY(!question(u"conflict"_s));
        QVERIFY(question(u"canSkip"_s));
        QVERIFY(question(u"canRetry"_s));
        m_operations->answer(Answer::Skip, false);
        finish();
        QCOMPARE(names(path(u"to/box"_s)), QStringList{u"z"_s});
    }

    void cancelKeepsSource_data() { copyAndMove(); }

    void cancelKeepsSource()
    {
        QFETCH(bool, moving);
        // On a different file system KIO has to copy the content.
        const QTemporaryDir other(u"/dev/shm/nexus-files-XXXXXX"_s);
        if (!other.isValid()) {
            QSKIP("There is no second file system.");
        }
        const QByteArray content(qsizetype{6} * 1024 * 1024, 'x');
        for (int number = 0; number < 6; ++number) {
            write(path(u"from/box/%1"_s.arg(number)), content);
        }
        const QList<QUrl> sources{url(path(u"from/box"_s))};
        if (moving) {
            m_operations->move(sources, url(other.path()));
        } else {
            m_operations->copy(sources, url(other.path()));
        }
        QCOMPARE(m_operations->tasks().size(), 1);
        const QPointer<FileTask> task = m_operations->tasks().constFirst();
        QTRY_VERIFY(!task || !names(other.path() + "/box"_L1).isEmpty());
        if (task) {
            task->cancel();
        }
        finish();
        // Every file is complete in at least one of the two places.
        for (int number = 0; number < 6; ++number) {
            const QString name = QString::number(number);
            const bool here = read(path(u"from/box/"_s + name)) == content;
            const bool there = read(other.path() + "/box/"_L1 + name) == content;
            QVERIFY2(here || (moving && there), qPrintable(name));
            // Half a file must not look like a whole one. The worker may still
            // be busy with its last block.
            const QString target = other.path() + "/box/"_L1 + name;
            QTRY_VERIFY2(!QFile::exists(target) || read(target) == content, qPrintable(name));
        }
    }

    void fullDiskKeepsSource()
    {
        // The small shared memory of a container is a disk that fills up.
        const QTemporaryDir other(u"/dev/shm/nexus-files-XXXXXX"_s);
        if (!other.isValid() || QStorageInfo(other.path()).bytesTotal() > qint64{128} * 1024 * 1024) {
            QSKIP("There is no small file system to fill.");
        }
        const qint64 size = QStorageInfo(other.path()).bytesTotal() + qint64{1024} * 1024;
        QFile large(path(u"from/large"_s));
        QVERIFY(large.open(QIODevice::WriteOnly) && large.resize(size));
        large.close();
        m_operations->move({url(large.fileName())}, url(other.path()));
        finish();
        QCOMPARE(m_failures->count(), 1);
        QVERIFY(m_failures->constFirst().constFirst().toString().contains(u"free space"_s));
        QCOMPARE(QFileInfo(large.fileName()).size(), size);
        QCOMPARE(names(other.path()), QStringList());
    }

    void movesAcrossFileSystems()
    {
        const QTemporaryDir other(u"/dev/shm/nexus-files-XXXXXX"_s);
        if (!other.isValid()) {
            QSKIP("There is no second file system.");
        }
        write(path(u"from/box/a"_s), "one");
        write(path(u"target"_s), "keep");
        QVERIFY(QFile::link(path(u"target"_s), path(u"from/box/link"_s)));
        m_operations->move({url(path(u"from/box"_s))}, url(other.path()));
        finish();
        QCOMPARE(names(path(u"from"_s)), QStringList());
        QCOMPARE(read(other.path() + "/box/a"_L1), "one");
        QVERIFY(QFileInfo(other.path() + "/box/link"_L1).isSymLink());
        QCOMPARE(read(path(u"target"_s)), "keep");
        m_operations->undo();
        finish();
        QCOMPARE(read(path(u"from/box/a"_s)), "one");
        QCOMPARE(names(other.path()), QStringList());
    }

private:
    /// Path in the temporary folder of this test. Ends the test program rather
    /// than give out a path outside of it.
    [[nodiscard]] QString path(const QString &name) const
    {
        const QString result = m_folder->filePath(name);
        if (!m_folder->isValid() || !result.startsWith(m_home.path() + "/work-"_L1) || name.isEmpty() ||
            name.startsWith(u".."_s) || name.contains("/../"_L1)) {
            qFatal("Path outside the test folder");
        }
        return result;
    }
    [[nodiscard]] bool question(const QString &key) const { return m_operations->question().value(key).toBool(); }
    void waitForQuestion() const { QTRY_VERIFY(!m_operations->question().isEmpty()); }
    void finish() const { QTRY_VERIFY_WITH_TIMEOUT(m_operations->tasks().isEmpty(), 15000); }

    static void copyAndMove()
    {
        QTest::addColumn<bool>("moving");
        QTest::newRow("copy") << false;
        QTest::newRow("move") << true;
    }

    void start(bool moving, const QStringList &sources)
    {
        QList<QUrl> urls;
        for (const QString &name : sources) {
            urls += url(path(u"from/"_s + name));
        }
        if (moving) {
            m_operations->move(urls, url(path(u"to"_s)));
        } else {
            m_operations->copy(urls, url(path(u"to"_s)));
        }
    }

    const apptest::TemporaryHome m_home;
    const PrivateBus m_bus;
    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<FileOperations> m_operations;
    std::unique_ptr<QSignalSpy> m_failures;
};

QTEST_GUILESS_MAIN(TestFileOperations)
#include "tst_fileoperations.moc"
