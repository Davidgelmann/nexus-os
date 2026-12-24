#include "fileswindowtest.h"

using namespace Qt::StringLiterals;
using namespace filestest;

/// Moving around in the window: selection, folders, path, search and views.
class TestFilesWindow : public FilesWindowTest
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

    void opensFolderFromCommandLine()
    {
        QCOMPARE(m_folder->url(), url(home(u"Documents"_s)));
        // Folders first, numbers by value, hidden files left out.
        QCOMPARE(nameAt(0), "Projects");
        QCOMPARE(row(u"Chapter 2.txt"_s) + 1, row(u"Chapter 10.txt"_s));
        QCOMPARE(row(u".secret"_s), -1);
        QCOMPARE(item(u"crumb-1"_s)->property("text").toString(), "Documents");
    }

    void movesWithKeyboard()
    {
        key(Qt::Key_Home);
        QCOMPARE(m_folder->selectedRows(), QList<int>{0});
        key(Qt::Key_Right);
        QCOMPARE(m_folder->selectedRows(), QList<int>{1});
        key(Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(m_folder->selectedRows(), (QList<int>{1, 2}));
        key(Qt::Key_Down);
        const int columns = item(u"view"_s)->property("columns").toInt();
        QVERIFY(columns > 2);
        QCOMPARE(m_folder->selectedRows(), QList<int>{2 + columns});
        key(Qt::Key_End);
        QCOMPARE(m_folder->selectedRows(), QList<int>{m_folder->count() - 1});
        QTest::keyClick(m_window, 'l');
        QTest::keyClick(m_window, 'e');
        QCOMPARE(m_folder->selectedRows(), QList<int>{row(u"Letter.odt"_s)});
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(m_folder->selectedCount(), m_folder->count());
        key(Qt::Key_Escape);
        QCOMPARE(m_folder->selectedCount(), 0);
    }

    void selectsWithMouse()
    {
        apptest::click(file(u"Budget.ods"_s));
        QCOMPARE(m_folder->selectedCount(), 1);
        clickWith(file(u"Letter.odt"_s), Qt::ControlModifier);
        QCOMPARE(m_folder->selectedCount(), 2);
        clickWith(file(u"Budget.ods"_s), Qt::ControlModifier);
        QCOMPARE(m_folder->selectedRows(), QList<int>{row(u"Letter.odt"_s)});
        apptest::click(file(u"Projects"_s));
        clickWith(file(u"Budget.ods"_s), Qt::ShiftModifier);
        QCOMPARE(m_folder->selectedCount(), row(u"Budget.ods"_s) + 1);

        // A frame drawn from the free space below selects what it touches.
        const QQuickItem *view = item(u"gridView"_s);
        const QPoint corner = view->mapToScene(QPointF(view->width() - 4, view->height() - 4)).toPoint();
        const QPoint target = file(u"Notes.md"_s)->mapToScene(QPointF(10, 10)).toPoint();
        QTest::mousePress(m_window, Qt::LeftButton, {}, corner);
        QCOMPARE(m_folder->selectedCount(), 0);
        QTest::mouseMove(m_window, (corner + target) / 2);
        QTest::mouseMove(m_window, target);
        QVERIFY(m_folder->selectedRows().contains(row(u"Notes.md"_s)));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, target);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, corner);
        QCOMPARE(m_folder->selectedCount(), 0);
    }

    void navigates()
    {
        m_folder->select(row(u"Projects"_s));
        key(Qt::Key_Return);
        QCOMPARE(m_navigation->url().fileName(), "Projects");
        settle();
        QTRY_COMPARE(item(u"emptyState"_s)->property("title").toString(), "This folder is empty");
        key(Qt::Key_Up, Qt::AltModifier);
        settle();
        // The folder that the user came from is selected.
        QTRY_COMPARE(m_folder->selectedRows(), QList<int>{row(u"Projects"_s)});
        key(Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(m_navigation->url().fileName(), "Projects");
        key(Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(m_navigation->url().fileName(), "Documents");
        settle();
        QTest::mouseDClick(m_window, Qt::LeftButton, {}, centre(file(u"Projects"_s)));
        QCOMPARE(m_navigation->url().fileName(), "Projects");
        settle();
        // New crumbs get their places with the next frame.
        waitUntilStill();
        apptest::click(item(u"crumb-0"_s));
        QCOMPARE(m_navigation->url(), url(m_home.path()));
    }

    void typesPath()
    {
        key(Qt::Key_L, Qt::ControlModifier);
        QCOMPARE(item(u"pathField"_s)->property("text").toString(), home(u"Documents"_s));
        type(u"~/Music"_s);
        key(Qt::Key_Return);
        QCOMPARE(m_navigation->url(), url(home(u"Music"_s)));

        key(Qt::Key_L, Qt::ControlModifier);
        type(u"/not/there"_s);
        key(Qt::Key_Return);
        QCOMPARE(m_navigation->url(), url(home(u"Music"_s)));
        QVERIFY(item(u"banner"_s)->property("text").toString().contains(u"/not/there"_s));
        key(Qt::Key_Escape);
        QVERIFY(find(u"pathField"_s) == nullptr);
    }

    void searches()
    {
        m_folder->selectAll();
        key(Qt::Key_F, Qt::ControlModifier);
        for (const char letter : {'c', 'h', 'a', 'p'}) {
            QTest::keyClick(m_window, letter);
        }
        QCOMPARE(m_folder->count(), 2);
        // Files that the search hides are not part of the selection any more.
        QCOMPARE(m_folder->selectedCount(), 2);
        settle();
        key(Qt::Key_Escape);
        QCOMPARE(m_folder->count(), Documents);
        QCOMPARE(m_folder->selectedCount(), 2);
        settle();
    }

    void sortsAndSwitchesViews()
    {
        apptest::click(item(u"viewButton"_s));
        settle();
        apptest::click(item(u"column-3"_s));
        settle();
        QCOMPARE(m_folder->sortKey(), FolderModel::SortKey::Size);
        QCOMPARE(nameAt(Documents - 1), "Song.mp3");
        apptest::click(item(u"column-3"_s));
        settle();
        QCOMPARE(nameAt(1), "Song.mp3");
        apptest::click(item(u"column-0"_s));
        settle();
        QVERIFY(!m_folder->descending());
        apptest::click(item(u"viewButton"_s));
        settle();
    }

    void showsChanges()
    {
        write(document(u"arrives.txt"_s), "x");
        QTRY_VERIFY(row(u"arrives.txt"_s) >= 0);
        QVERIFY(QFile::remove(document(u"arrives.txt"_s)));
        QTRY_COMPARE(row(u"arrives.txt"_s), -1);
        key(Qt::Key_H, Qt::ControlModifier);
        QTRY_VERIFY(row(u".secret"_s) >= 0);
        settle();
        key(Qt::Key_H, Qt::ControlModifier);
        QTRY_COMPARE(row(u".secret"_s), -1);
        settle();
    }

    void vanishedFolder()
    {
        const QString path = document(u"Projects/short"_s);
        QVERIFY(QDir().mkpath(path));
        show(url(path));
        QVERIFY(QDir().rmdir(path));
        QTRY_VERIFY(!m_folder->error().isEmpty());
        QTRY_COMPARE(item(u"banner"_s)->property("text").toString(), m_folder->error());
    }

    void narrowWindowHasPlacesInMenu()
    {
        m_window->setWidth(480);
        QTRY_VERIFY(find(u"sidebar"_s) == nullptr);
        apptest::click(item(u"placesButton"_s));
        QTRY_VERIFY(apptest::findByText(m_window, u"Eject STICK"_s) != nullptr);
        // Only drives can be ejected.
        QVERIFY(apptest::findByText(m_window, u"Eject Home"_s) == nullptr);
        choose(u"Pictures"_s);
        QCOMPARE(m_navigation->url(), url(home(u"Pictures"_s)));
        m_window->setWidth(1080);
        QTRY_VERIFY(find(u"sidebar"_s) != nullptr);
    }
};

QTEST_MAIN(TestFilesWindow)
#include "tst_fileswindow.moc"
