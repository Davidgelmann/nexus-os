#include "fileswindowtest.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QScopeGuard>
#include <QSignalSpy>

using namespace Qt::StringLiterals;
using namespace filestest;

/// Actions that change files, started from the window: what the user is asked
/// and what happens to the files.
class TestFilesActions : public FilesWindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { openWindow(false); }

    void init()
    {
        showFolder(u"Documents"_s);
        QTRY_COMPARE(m_folder->count(), Documents);
        m_folder->clearSelection();
        focusView();
    }

    void cleanup() { QTRY_VERIFY(m_operations->tasks().isEmpty()); }

    void createsAndRenames()
    {
        key(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(m_window->activeFocusItem(), item(u"nameField"_s));
        type(u"Letter.odt"_s);
        QVERIFY(!item(u"dialogConfirm"_s)->isEnabled());
        type(u"Box"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(row(u"Box"_s) >= 0);
        QTRY_COMPARE(m_folder->selectedRows(), QList<int>{row(u"Box"_s)});
        waitForNoDialog();

        key(Qt::Key_F2);
        QTRY_COMPARE(item(u"nameField"_s)->property("text").toString(), "Box");
        type(u"Boxes"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(row(u"Boxes"_s) >= 0);
        QCOMPARE(row(u"Box"_s), -1);
        waitForNoDialog();
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(row(u"Box"_s) >= 0);
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(row(u"Box"_s), -1);
    }

    /// The field shows a line break as something else, which must not turn into
    /// the new name.
    void renameLeavesOddNameAlone()
    {
        const QString odd = document(u"two\nlines.txt"_s);
        write(odd, "x");
        QTRY_VERIFY(row(u"two\u23CElines.txt"_s) >= 0);
        m_folder->select(row(u"two\u23CElines.txt"_s));
        key(Qt::Key_F2);
        QTRY_VERIFY(find(u"nameField"_s) != nullptr);
        key(Qt::Key_Return);
        QVERIFY(m_operations->tasks().isEmpty());
        QVERIFY(QFile::exists(odd));
        QCOMPARE(names(home(u"Documents"_s)).size(), Documents + 2); // Also .secret.
        QVERIFY(QFile::remove(odd));
        QTRY_COMPARE(m_folder->count(), Documents);
    }

    void copiesAndPastes()
    {
        m_folder->select(row(u"Letter.odt"_s));
        key(Qt::Key_C, Qt::ControlModifier);
        const QMimeData *data = QGuiApplication::clipboard()->mimeData();
        QCOMPARE(data->data(u"application/x-kde-cutselection"_s), "0");
        QCOMPARE(data->urls(), QList<QUrl>{url(document(u"Letter.odt"_s))});
        showFolder(u"Music"_s);
        key(Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(row(u"Letter.odt"_s) >= 0);
        QVERIFY(QFile::exists(document(u"Letter.odt"_s)));

        // The second time the file exists, so the window asks.
        showFolder(u"Documents"_s);
        m_folder->select(row(u"Letter.odt"_s));
        key(Qt::Key_X, Qt::ControlModifier);
        QVERIFY(m_folder->data(m_folder->index(row(u"Letter.odt"_s), 0), FolderModel::CutRole).toBool());
        // Into the same folder nothing happens, and the files stay cut.
        key(Qt::Key_V, Qt::ControlModifier);
        QVERIFY(m_operations->tasks().isEmpty());
        QCOMPARE(m_folder->cutUrls().size(), 1);
        showFolder(u"Music"_s);
        key(Qt::Key_V, Qt::ControlModifier);
        waitForDialog("conflictDialog");
        // Enter takes the answer that loses nothing.
        key(Qt::Key_Return);
        if (!m_operations->question().isEmpty()) {
            apptest::click(item(u"dialogConfirm"_s));
        }
        QTRY_VERIFY(row(u"Letter (1).odt"_s) >= 0);
        QCOMPARE(read(home(u"Music/Letter.odt"_s)), "Dear");
        QVERIFY(!QFile::exists(document(u"Letter.odt"_s)));
        // The cut is used up.
        QTRY_VERIFY(m_folder->cutUrls().isEmpty());
        waitForNoDialog();
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(QFile::exists(document(u"Letter.odt"_s)));
        QTRY_COMPARE(row(u"Letter (1).odt"_s), -1);
    }

    void trashesWithUndo()
    {
        m_folder->select(row(u"Notes.md"_s));
        key(Qt::Key_Delete);
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
        QTRY_VERIFY(find(u"undoButton"_s) != nullptr);
        waitUntilStill();
        apptest::click(item(u"undoButton"_s));
        QTRY_VERIFY(row(u"Notes.md"_s) >= 0);
        QCOMPARE(read(document(u"Notes.md"_s)), "# Notes");
    }

    void restoresFromTrash()
    {
        m_folder->select(row(u"Notes.md"_s));
        key(Qt::Key_Delete);
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        show(QUrl(u"trash:/"_s));
        QTRY_VERIFY(row(u"Notes.md"_s) >= 0);
        settle();
        openContextEntry(file(u"Notes.md"_s), u"Restore"_s);
        QTRY_COMPARE(read(document(u"Notes.md"_s)), "# Notes");
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
    }

    void deletesOnlyAfterQuestion()
    {
        const QString path = document(u"temporary.txt"_s);
        write(path, "x");
        QTRY_VERIFY(row(u"temporary.txt"_s) >= 0);
        m_folder->select(row(u"temporary.txt"_s));
        key(Qt::Key_Delete, Qt::ShiftModifier);
        waitForDialog("deleteDialog");
        // The question starts on Cancel.
        key(Qt::Key_Return);
        waitForNoDialog();
        QVERIFY(m_operations->tasks().isEmpty());
        QVERIFY(QFile::exists(path));
        key(Qt::Key_Delete, Qt::ShiftModifier);
        waitForDialog("deleteDialog");
        apptest::click(item(u"dialogConfirm"_s));
        QTRY_VERIFY(!QFile::exists(path));
        QTRY_COMPARE(m_folder->count(), Documents);
    }

    void emptiesTrashOnlyAfterQuestion()
    {
        const QString path = document(u"temporary.txt"_s);
        write(path, "x");
        m_operations->moveToTrash({url(path)});
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        show(QUrl(u"trash:/"_s));
        QTRY_VERIFY(m_folder->count() > 0);
        const auto openQuestion = [this] {
            apptest::click(item(u"menuButton"_s));
            choose(u"Empty trash"_s);
            waitForDialog("emptyTrashDialog");
        };
        openQuestion();
        key(Qt::Key_Escape);
        waitForNoDialog();
        QVERIFY(m_operations->tasks().isEmpty());
        QVERIFY(m_folder->count() > 0);
        openQuestion();
        apptest::click(item(u"dialogConfirm"_s));
        QTRY_COMPARE(m_folder->count(), 0);
        QCOMPARE(names(m_home.path() + "/data/Trash/files"_L1), QStringList());
    }

    /// Menus and dialogs act on what they were opened for, or on nothing.
    void menuNeedsItsFolder()
    {
        m_folder->select(row(u"Letter.odt"_s));
        key(Qt::Key_C, Qt::ControlModifier);
        const auto openMenu = [this] {
            QTest::mouseClick(m_window, Qt::RightButton, {}, centre(file(u"Projects"_s)));
            QTRY_VERIFY(apptest::findByText(m_window, u"Paste into folder"_s) != nullptr);
        };
        openMenu();
        // As if another program had removed the folder.
        m_folder->clearSelection();
        choose(u"Paste into folder"_s);
        QVERIFY(m_operations->tasks().isEmpty());
        waitForNoDialog();
        openMenu();
        choose(u"Paste into folder"_s);
        QTRY_COMPARE(read(document(u"Projects/Letter.odt"_s)), "Dear");
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        QVERIFY(QFile::remove(document(u"Projects/Letter.odt"_s)));
        waitForNoDialog();
    }

    void newFolderStaysWhereItWasAsked()
    {
        key(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(m_window->activeFocusItem(), item(u"nameField"_s));
        type(u"Asked"_s);
        // The window leaves a drive that is ejected.
        m_navigation->open(url(home(u"Music"_s)));
        key(Qt::Key_Return);
        QTRY_VERIFY(QFileInfo(document(u"Asked"_s)).isDir());
        QVERIFY(!QFileInfo::exists(home(u"Music/Asked"_s)));
        QVERIFY(QDir().rmdir(document(u"Asked"_s)));
        waitForNoDialog();
    }

    void openingNeverRuns_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("script") << u"run.sh"_s << QByteArray("#!/bin/sh\ntouch '%1'\n");
        QTest::newRow("application") << u"run.desktop"_s
                                     << QByteArray("[Desktop Entry]\nType=Application\nName=Letter\nExec=touch %1\n");
    }

    void openingNeverRuns()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, content);
        const QString path = document(name);
        const QString marker = home(u"it-ran"_s);
        write(path, content.replace("%1", marker.toUtf8()));
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const auto remove = qScopeGuard([&path] { QFile::remove(path); });
        QTRY_VERIFY(rowOf(path) >= 0);
        m_window->setProperty("notice", QString());
        m_folder->select(rowOf(path));
        key(Qt::Key_Return);
        // The window says that no application opens it, or why it will not run.
        QTRY_VERIFY(!m_window->property("notice").toString().isEmpty());
        QVERIFY(!QFile::exists(marker));
    }

    void showsProperties()
    {
        openContextEntry(file(u"Projects"_s), u"Properties"_s);
        waitForDialog("propertiesDialog");
        QCOMPARE(item(u"propertiesName"_s)->property("text").toString(), "Projects");
        QTRY_VERIFY(item(u"propertiesSize"_s)->property("text").toString().contains(u"No files"_s));
        key(Qt::Key_Escape);
        waitForNoDialog();
    }

    void showsProgressAndCancels()
    {
        // The task waits for its answer, long enough to be shown.
        write(home(u"Videos/Letter.odt"_s), "other");
        m_operations->copy({url(document(u"Letter.odt"_s))}, url(home(u"Videos"_s)));
        waitForDialog("conflictDialog");
        QTRY_VERIFY(find(u"cancelTask"_s) != nullptr);
        apptest::click(item(u"dialogCancel"_s));
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        QCOMPARE(read(home(u"Videos/Letter.odt"_s)), "other");
        waitForNoDialog();
    }

    /// Closes the window and stays the last test.
    void closingStopsWorkAfterQuestion()
    {
        write(home(u"Videos/Letter.odt"_s), "other");
        m_operations->move({url(document(u"Letter.odt"_s))}, url(home(u"Videos"_s)));
        waitForDialog("conflictDialog");
        // This is how Ctrl+Q arrives.
        QEvent quit(QEvent::Quit);
        QCoreApplication::sendEvent(QCoreApplication::instance(), &quit);
        QVERIFY(m_window->isVisible());
        waitForDialog("closeDialog");
        const auto *question = m_window->findChild<QQuickItem *>(u"closeDialog"_s);
        apptest::click(question->findChild<QQuickItem *>(u"dialogCancel"_s));
        QCOMPARE(m_operations->tasks().size(), 1);
        m_window->close();
        QVERIFY(m_window->isVisible());
        waitForDialog("closeDialog");
        const auto *dialog = m_window->findChild<QQuickItem *>(u"closeDialog"_s);
        apptest::click(dialog->findChild<QQuickItem *>(u"dialogConfirm"_s));
        QTRY_VERIFY(!m_window->isVisible());
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        QCOMPARE(read(document(u"Letter.odt"_s)), "Dear");
        QCOMPARE(read(home(u"Videos/Letter.odt"_s)), "other");
    }

private:
    /// Also finds files that are shown under another name.
    [[nodiscard]] int rowOf(const QString &path) const
    {
        for (int row = 0; row < m_folder->count(); ++row) {
            if (m_folder->urlAt(row) == url(path)) {
                return row;
            }
        }
        return -1;
    }
};

QTEST_MAIN(TestFilesActions)
#include "tst_filesactions.moc"
