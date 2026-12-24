#include "fileswindowtest.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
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
        QTRY_VERIFY(isStill());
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
};

QTEST_MAIN(TestFilesActions)
#include "tst_filesactions.moc"
