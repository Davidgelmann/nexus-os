#include "apptest.h"
#include "filestest.h"
#include "foldermodel.h"
#include "launchrequest.h"
#include "navigation.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QPainter>

#include <tuple>

using namespace Qt::StringLiterals;
using namespace filestest;

/// The real window, used with mouse and keyboard on a temporary home folder.
class TestFilesWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_bus.isRunning());
        QVERIFY(m_home.path().startsWith(QDir::tempPath()));
        QCOMPARE(QDir::homePath(), m_home.path());
        for (const QString &name : {u"Desktop"_s, u"Documents"_s, u"Downloads"_s, u"Music"_s, u"Pictures"_s, u"Videos"_s}) {
            QVERIFY(QDir(m_home.path()).mkpath(name));
        }
        fillDocuments();
        LaunchRequest::instance().set({}, {u"Documents"_s}, m_home.path());
        m_window = apptest::loadWindow(m_engine, "Nexus.Files");
        QVERIFY(m_window != nullptr);
        m_folder = m_window->findChild<FolderModel *>(u"folder"_s);
        m_navigation = m_window->findChild<Navigation *>(u"navigation"_s);
        m_operations = m_window->findChild<FileOperations *>(u"operations"_s);
        QVERIFY(m_folder != nullptr && m_navigation != nullptr && m_operations != nullptr);
    }

    void init()
    {
        m_navigation->open(url(m_home.path() + "/Documents"_L1));
        settle();
        m_folder->clearSelection();
    }

    void opensFolderFromCommandLine()
    {
        QCOMPARE(m_folder->url(), url(m_home.path() + "/Documents"_L1));
        QCOMPARE(m_folder->count(), 13);
        // Folders first, numbers by value, hidden files left out.
        QCOMPARE(m_folder->data(m_folder->index(0, 0), FolderModel::NameRole).toString(), "Projects");
        QCOMPARE(row(u"Chapter 2.txt"_s) + 1, row(u"Chapter 10.txt"_s));
        QCOMPARE(row(u".secret"_s), -1);
        QCOMPARE(item("crumb-1")->property("text").toString(), "Documents");
    }

    void pictures()
    {
        QTest::qWait(1500); // Thumbnails come from another process.
        apptest::click(file(u"Letter.odt"_s));
        save(u"grid"_s);
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(m_folder->selectedCount(), m_folder->count());
        m_folder->clearSelection();
        toggleView();
        apptest::click(file(u"Letter.odt"_s));
        save(u"list"_s);
        toggleView();
    }

    void movesWithKeyboard()
    {
        focusView();
        key(Qt::Key_Home);
        QCOMPARE(m_folder->selectedRows(), QList<int>{0});
        key(Qt::Key_Right);
        QCOMPARE(m_folder->selectedRows(), QList<int>{1});
        key(Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(m_folder->selectedRows(), (QList<int>{1, 2}));
        key(Qt::Key_Down);
        const int columns = item("view")->property("columns").toInt();
        QVERIFY(columns > 2);
        QCOMPARE(m_folder->selectedRows(), QList<int>{2 + columns});
        key(Qt::Key_End);
        QCOMPARE(m_folder->selectedRows(), QList<int>{m_folder->count() - 1});
        QTest::keyClick(m_window, 'l');
        QTest::keyClick(m_window, 'e');
        QCOMPARE(m_folder->selectedRows(), QList<int>{row(u"Letter.odt"_s)});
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
        QQuickItem *view = item("gridView");
        const QPoint corner = view->mapToScene(QPointF(view->width() - 4, view->height() - 4)).toPoint();
        const QPoint target = file(u"Notes.md"_s)->mapToScene(QPointF(10, 10)).toPoint();
        QTest::mousePress(m_window, Qt::LeftButton, {}, corner);
        QCOMPARE(m_folder->selectedCount(), 0);
        QTest::mouseMove(m_window, (corner + target) / 2);
        QTest::mouseMove(m_window, target);
        QVERIFY(m_folder->selectedRows().contains(row(u"Notes.md"_s)));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, target);
        const QPoint empty = view->mapToScene(QPointF(view->width() - 4, view->height() - 4)).toPoint();
        QTest::mouseClick(m_window, Qt::LeftButton, {}, empty);
        QCOMPARE(m_folder->selectedCount(), 0);
    }

    void navigates()
    {
        focusView();
        m_folder->select(row(u"Projects"_s));
        key(Qt::Key_Return);
        QCOMPARE(m_navigation->url().fileName(), "Projects");
        settle();
        QTRY_COMPARE(item("emptyState")->property("title").toString(), "This folder is empty");
        save(u"empty"_s);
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
        apptest::click(item("crumb-0"));
        QCOMPARE(m_navigation->url(), url(m_home.path()));
    }

    void typesPath()
    {
        focusView();
        key(Qt::Key_L, Qt::ControlModifier);
        QQuickItem *field = item("pathField");
        QCOMPARE(field->property("text").toString(), m_home.path() + "/Documents"_L1);
        field->setProperty("text", u"~/Music"_s);
        key(Qt::Key_Return);
        QCOMPARE(m_navigation->url(), url(m_home.path() + "/Music"_L1));

        key(Qt::Key_L, Qt::ControlModifier);
        item("pathField")->setProperty("text", u"/not/there"_s);
        key(Qt::Key_Return);
        QCOMPARE(m_navigation->url(), url(m_home.path() + "/Music"_L1));
        QVERIFY(item("banner")->property("text").toString().contains(u"/not/there"_s));
        save(u"path"_s);
        key(Qt::Key_Escape);
        QVERIFY(apptest::findByName(m_window, u"pathField"_s) == nullptr);
    }

    void searches()
    {
        focusView();
        m_folder->selectAll();
        key(Qt::Key_F, Qt::ControlModifier);
        for (const char letter : {'c', 'h', 'a', 'p'}) {
            QTest::keyClick(m_window, letter);
        }
        QCOMPARE(m_folder->count(), 2);
        // Files that the search hides are not part of the selection any more.
        QCOMPARE(m_folder->selectedCount(), 2);
        QTest::qWait(400);
        save(u"search"_s);
        key(Qt::Key_Escape);
        QCOMPARE(m_folder->count(), 13);
        QCOMPARE(m_folder->selectedCount(), 2);
    }

    void showsChanges()
    {
        write(m_home.path() + "/Documents/arrives.txt"_L1, "x");
        QTRY_VERIFY(row(u"arrives.txt"_s) >= 0);
        QVERIFY(QFile::remove(m_home.path() + "/Documents/arrives.txt"_L1));
        QTRY_COMPARE(row(u"arrives.txt"_s), -1);
        key(Qt::Key_H, Qt::ControlModifier);
        QTRY_VERIFY(row(u".secret"_s) >= 0);
        key(Qt::Key_H, Qt::ControlModifier);
        QTRY_COMPARE(row(u".secret"_s), -1);
    }

    void createsAndRenames()
    {
        focusView();
        key(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(m_window->activeFocusItem(), item("nameField"));
        type(u"Letter.odt"_s);
        QVERIFY(!item("dialogConfirm")->isEnabled());
        settleDialog("nameDialog");
        save(u"name"_s);
        item("nameField")->setProperty("text", u"Box"_s);
        key(Qt::Key_Return);
        QTRY_COMPARE(m_folder->selectedRows(), QList<int>{row(u"Box"_s)});
        QVERIFY(row(u"Box"_s) >= 0);

        key(Qt::Key_F2);
        QTRY_COMPARE(item("nameField")->property("text").toString(), "Box");
        type(u"Boxes"_s);
        key(Qt::Key_Return);
        QTRY_VERIFY(row(u"Boxes"_s) >= 0);
        QCOMPARE(row(u"Box"_s), -1);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(row(u"Box"_s) >= 0);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(row(u"Box"_s), -1);
    }

    /// The field shows a line break as something else, which must not turn into
    /// the new name.
    void renameLeavesOddNameAlone()
    {
        const QString odd = m_home.path() + "/Documents/two\nlines.txt"_L1;
        write(odd, "x");
        QTRY_VERIFY(row(u"two\u23CElines.txt"_s) >= 0);
        m_folder->select(row(u"two\u23CElines.txt"_s));
        focusView();
        key(Qt::Key_F2);
        QTRY_VERIFY(apptest::findByName(m_window, u"nameField"_s) != nullptr);
        key(Qt::Key_Return);
        QVERIFY(m_operations->tasks().isEmpty());
        QVERIFY(QFile::exists(odd));
        QVERIFY(QFile::remove(odd));
        QTRY_COMPARE(m_folder->count(), 13);
    }

    void copiesAndPastes()
    {
        focusView();
        m_folder->select(row(u"Letter.odt"_s));
        key(Qt::Key_C, Qt::ControlModifier);
        const QMimeData *data = QGuiApplication::clipboard()->mimeData();
        QCOMPARE(data->data(u"application/x-kde-cutselection"_s), "0");
        QCOMPARE(data->urls(), QList<QUrl>{url(m_home.path() + "/Documents/Letter.odt"_L1)});
        m_navigation->open(url(m_home.path() + "/Music"_L1));
        settle();
        key(Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(row(u"Letter.odt"_s) >= 0);
        QVERIFY(QFile::exists(m_home.path() + "/Documents/Letter.odt"_L1));

        // The second time the file exists, so the window asks.
        m_navigation->open(url(m_home.path() + "/Documents"_L1));
        settle();
        m_folder->select(row(u"Letter.odt"_s));
        key(Qt::Key_X, Qt::ControlModifier);
        QVERIFY(m_folder->data(m_folder->index(row(u"Letter.odt"_s), 0), FolderModel::CutRole).toBool());
        m_navigation->open(url(m_home.path() + "/Music"_L1));
        settle();
        key(Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(apptest::findByName(m_window, u"conflictChoice"_s) != nullptr);
        settleDialog("conflictDialog");
        save(u"conflict"_s);
        // Enter takes the answer that loses nothing.
        key(Qt::Key_Return);
        if (!m_operations->question().isEmpty()) {
            apptest::click(item("dialogConfirm"));
        }
        QTRY_VERIFY(row(u"Letter (1).odt"_s) >= 0);
        QCOMPARE(read(m_home.path() + "/Music/Letter.odt"_L1), "Dear");
        QVERIFY(!QFile::exists(m_home.path() + "/Documents/Letter.odt"_L1));
        // The cut is used up.
        QTRY_VERIFY(m_folder->cutUrls().isEmpty());
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(QFile::exists(m_home.path() + "/Documents/Letter.odt"_L1));
        QTRY_COMPARE(row(u"Letter (1).odt"_s), -1);
    }

    void trashesWithUndo()
    {
        focusView();
        m_folder->select(row(u"Notes.md"_s));
        key(Qt::Key_Delete);
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
        QTRY_VERIFY(apptest::findByName(m_window, u"undoButton"_s) != nullptr);
        QTest::qWait(300);
        save(u"trashed"_s);
        apptest::click(item("undoButton"));
        QTRY_VERIFY(row(u"Notes.md"_s) >= 0);
        QCOMPARE(read(m_home.path() + "/Documents/Notes.md"_L1), "# Notes");
    }

    void restoresFromTrash()
    {
        focusView();
        m_folder->select(row(u"Notes.md"_s));
        key(Qt::Key_Delete);
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        m_navigation->open(QUrl(u"trash:/"_s));
        settle();
        QTRY_VERIFY(row(u"Notes.md"_s) >= 0);
        QTest::mouseClick(m_window, Qt::RightButton, {}, centre(file(u"Notes.md"_s)));
        QTest::qWait(300);
        save(u"trash"_s);
        apptest::click(apptest::findByText(m_window, u"Restore"_s));
        QTRY_COMPARE(read(m_home.path() + "/Documents/Notes.md"_L1), "# Notes");
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
    }

    void deletesOnlyAfterQuestion()
    {
        const QString path = m_home.path() + "/Documents/temporary.txt"_L1;
        write(path, "x");
        QTRY_VERIFY(row(u"temporary.txt"_s) >= 0);
        m_folder->select(row(u"temporary.txt"_s));
        focusView();
        key(Qt::Key_Delete, Qt::ShiftModifier);
        settleDialog("deleteDialog");
        save(u"delete"_s);
        // The question starts on Cancel.
        key(Qt::Key_Return);
        QTest::qWait(200);
        QVERIFY(QFile::exists(path));
        key(Qt::Key_Delete, Qt::ShiftModifier);
        settleDialog("deleteDialog");
        apptest::click(item("dialogConfirm"));
        QTRY_VERIFY(!QFile::exists(path));
        QTRY_COMPARE(m_folder->count(), 13);
    }

    void emptiesTrashOnlyAfterQuestion()
    {
        const QString path = m_home.path() + "/Documents/temporary.txt"_L1;
        write(path, "x");
        m_operations->moveToTrash({url(path)});
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        m_navigation->open(QUrl(u"trash:/"_s));
        settle();
        QTRY_VERIFY(m_folder->count() > 0);
        const auto openQuestion = [this] {
            apptest::click(item("menuButton"));
            QTest::qWait(250);
            apptest::click(apptest::findByText(m_window, u"Empty trash"_s));
            settleDialog("emptyTrashDialog");
        };
        openQuestion();
        key(Qt::Key_Escape);
        QTest::qWait(200);
        QVERIFY(m_folder->count() > 0);
        openQuestion();
        apptest::click(item("dialogConfirm"));
        QTRY_COMPARE(m_folder->count(), 0);
    }

    void showsProperties()
    {
        apptest::click(file(u"Projects"_s));
        openContextEntry(file(u"Projects"_s), u"Properties"_s);
        settleDialog("propertiesDialog");
        QCOMPARE(item("propertiesName")->property("text").toString(), "Projects");
        QTRY_VERIFY(item("propertiesSize")->property("text").toString().contains(u"No files"_s));
        key(Qt::Key_Escape);
        QTest::qWait(300);

        openContextEntry(file(u"Beach.png"_s), u"Properties"_s);
        settleDialog("propertiesDialog");
        save(u"properties"_s);
        key(Qt::Key_Escape);
        QTest::qWait(300);
    }

    void menus()
    {
        QTest::mouseClick(m_window, Qt::RightButton, {}, centre(file(u"Budget.ods"_s)));
        QCOMPARE(m_folder->selectedRows(), QList<int>{row(u"Budget.ods"_s)});
        QTest::qWait(300);
        save(u"menu"_s);
        key(Qt::Key_Escape);
        apptest::click(item("menuButton"));
        QTest::qWait(300);
        save(u"main-menu"_s);
        key(Qt::Key_Escape);
        QTest::qWait(250);
    }

    void vanishedFolder()
    {
        const QString path = m_home.path() + "/Documents/Projects/short"_L1;
        QVERIFY(QDir().mkpath(path));
        m_navigation->open(url(path));
        settle();
        QVERIFY(QDir().rmdir(path));
        QTRY_VERIFY(!m_folder->error().isEmpty());
        QTRY_COMPARE(item("banner")->property("text").toString(), m_folder->error());
        QTest::qWait(300);
        save(u"vanished"_s);
    }

    void narrow()
    {
        m_window->setWidth(480);
        QTRY_VERIFY(apptest::findByName(m_window, u"sidebar"_s) == nullptr);
        settle();
        QTest::qWait(300);
        save(u"narrow"_s);
        apptest::click(item("placesButton"));
        QTest::qWait(300);
        save(u"narrow-places"_s);
        apptest::click(apptest::findByText(m_window, u"Pictures"_s));
        QCOMPARE(m_navigation->url(), url(m_home.path() + "/Pictures"_L1));
        QTest::qWait(250);
        m_navigation->back();
        settle();
        toggleView();
        save(u"narrow-list"_s);
        toggleView();
        m_window->setWidth(1080);
        QTRY_VERIFY(apptest::findByName(m_window, u"sidebar"_s) != nullptr);
    }

private:
    void fillDocuments()
    {
        const QString folder = m_home.path() + "/Documents/"_L1;
        QVERIFY(QDir().mkpath(folder + "Projects"_L1));
        write(folder + "Budget.ods"_L1, QByteArray(48000, 'x'));
        write(folder + "Letter.odt"_L1, "Dear");
        write(folder + "Chapter 2.txt"_L1, "two");
        write(folder + "Chapter 10.txt"_L1, "ten");
        write(folder + "Notes.md"_L1, "# Notes");
        write(folder + "Song.mp3"_L1, QByteArray(3200000, 'x'));
        write(folder + "Film.mkv"_L1, QByteArray(64, 'x'));
        write(folder + "backup.tar.gz"_L1, QByteArray(900, 'x'));
        write(folder + "A very long file name that does not fit into two lines of the grid view.pdf"_L1, "%PDF-1.4");
        write(folder + ".secret"_L1, "x");
        for (const auto &[name, top, bottom] : {std::tuple(u"Beach.png"_s, 0xff7ec8e3, 0xfff5deb3),
                                                std::tuple(u"Forest.png"_s, 0xffa8e6a1, 0xff1b5e20)}) {
            QImage image(640, 420, QImage::Format_RGB32);
            QPainter painter(&image);
            QLinearGradient gradient(0, 0, 0, 420);
            gradient.setColorAt(0, QColor(top));
            gradient.setColorAt(1, QColor(bottom));
            painter.fillRect(image.rect(), gradient);
            painter.end();
            QVERIFY(image.save(folder + name));
        }
        QVERIFY(QFile::link(folder + "Letter.odt"_L1, folder + "Shortcut to letter"_L1));
    }

    QQuickItem *item(const char *name) const { return apptest::findByName(m_window, QString::fromLatin1(name)); }

    [[nodiscard]] int row(const QString &name) const
    {
        for (int row = 0; row < m_folder->count(); ++row) {
            if (m_folder->data(m_folder->index(row, 0), FolderModel::NameRole).toString() == name) {
                return row;
            }
        }
        return -1;
    }
    QQuickItem *file(const QString &name) const { return item(qPrintable("file-"_L1 + QString::number(row(name)))); }
    static QPoint centre(const QQuickItem *item)
    {
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    }

    void key(Qt::Key key, Qt::KeyboardModifiers modifiers = {}) const { QTest::keyClick(m_window, key, modifiers); }
    void type(const QString &text) const { m_window->activeFocusItem()->setProperty("text", text); }
    void clickWith(QQuickItem *target, Qt::KeyboardModifiers modifiers) const
    {
        QTest::mouseClick(m_window, Qt::LeftButton, modifiers, centre(target));
    }
    void focusView() const { item("view")->forceActiveFocus(); }

    void openContextEntry(QQuickItem *target, const QString &entry) const
    {
        QTest::mouseClick(m_window, Qt::RightButton, {}, centre(target));
        QTest::qWait(250);
        apptest::click(apptest::findByText(m_window, entry));
    }

    /// Waits until the folder is loaded and nothing moves any more.
    void settle() const
    {
        QTRY_VERIFY(!m_folder->loading());
        QTest::qWait(550);
    }
    void settleDialog(const char *name) const
    {
        auto *dialog = m_window->findChild<QQuickItem *>(QString::fromLatin1(name));
        QVERIFY(dialog != nullptr);
        QTRY_VERIFY(dialog->property("open").toBool());
        QTRY_COMPARE(dialog->opacity(), 1.0);
        QTest::qWait(250);
    }
    void toggleView() const
    {
        if (QQuickItem *button = apptest::findByName(m_window, u"viewButton"_s)) {
            apptest::click(button);
        } else {
            apptest::click(item("menuButton"));
            QTest::qWait(250);
            const QString text = item("view")->property("grid").toBool() ? u"Show as list"_s : u"Show as grid"_s;
            apptest::click(apptest::findByText(m_window, text));
        }
        QTest::qWait(1000);
    }

    /// One picture in light and one in dark mode.
    void save(const QString &name)
    {
        auto *theme = m_engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
        QVERIFY(theme != nullptr);
        for (const bool dark : {false, true}) {
            theme->setProperty("mode", dark ? 2 : 1);
            QTest::qWait(250);
            QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                         "files-"_L1 + name + (dark ? "-dark"_L1 : "-light"_L1)));
        }
        theme->setProperty("mode", 1);
    }

    const apptest::TemporaryHome m_home;
    const PrivateBus m_bus;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    FolderModel *m_folder = nullptr;
    Navigation *m_navigation = nullptr;
    FileOperations *m_operations = nullptr;
};

QTEST_MAIN(TestFilesWindow)
#include "tst_fileswindow.moc"
