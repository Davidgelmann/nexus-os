#include "fileswindowtest.h"

using namespace Qt::StringLiterals;
using namespace filestest;

/// Pictures of the window for review by a person. Here everything moves as it
/// does for the user, so this also checks that the files end in their places.
class TestFilesPictures : public FilesWindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { openWindow(true); }

    void init()
    {
        showFolder(u"Documents"_s);
        QTRY_COMPARE(m_folder->count(), Documents);
        m_folder->clearSelection();
        focusView();
    }

    void views()
    {
        waitForThumbnail(u"Beach.png"_s);
        apptest::click(file(u"Letter.odt"_s));
        save(u"grid"_s);
        apptest::click(item(u"viewButton"_s));
        settle();
        waitForThumbnail(u"Beach.png"_s);
        save(u"list"_s);
        apptest::click(item(u"viewButton"_s));
        settle();
    }

    void search()
    {
        for (int round = 0; round < 3; ++round) {
            key(Qt::Key_F, Qt::ControlModifier);
            for (const char letter : {'c', 'h', 'a', 'p'}) {
                QTest::keyClick(m_window, letter);
                // At different points of the movement.
                QTest::qWait(round * 40);
            }
            if (round == 0) {
                settle();
                save(u"search"_s);
            }
            key(Qt::Key_Escape);
            QCOMPARE(m_folder->count(), Documents);
            settle();
        }
        for (int round = 0; round < 4; ++round) {
            key(Qt::Key_H, Qt::ControlModifier);
            QTest::qWait(round * 40);
        }
        settle();
        save(u"after-search"_s);
    }

    void places()
    {
        showFolder(u"Documents/Projects"_s);
        save(u"empty"_s);
        key(Qt::Key_L, Qt::ControlModifier);
        type(u"/not/there"_s);
        key(Qt::Key_Return);
        save(u"path"_s);
        key(Qt::Key_Escape);

        const QString path = document(u"Projects/short"_s);
        QVERIFY(QDir().mkpath(path));
        show(url(path));
        QVERIFY(QDir().rmdir(path));
        QTRY_VERIFY(!m_folder->error().isEmpty());
        save(u"vanished"_s);
    }

    void menus()
    {
        QTest::mouseClick(m_window, Qt::RightButton, {}, centre(file(u"Budget.ods"_s)));
        QCOMPARE(m_folder->selectedRows(), QList<int>{row(u"Budget.ods"_s)});
        save(u"menu"_s);
        key(Qt::Key_Escape);
        waitForNoDialog();
        apptest::click(item(u"menuButton"_s));
        save(u"main-menu"_s);
        key(Qt::Key_Escape);
        waitForNoDialog();
    }

    void dialogs()
    {
        key(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        waitForDialog("nameDialog");
        type(u"Letter.odt"_s);
        save(u"name"_s);
        key(Qt::Key_Escape);
        waitForNoDialog();

        m_folder->select(row(u"Letter.odt"_s));
        key(Qt::Key_Delete, Qt::ShiftModifier);
        waitForDialog("deleteDialog");
        save(u"delete"_s);
        key(Qt::Key_Escape);
        waitForNoDialog();

        openContextEntry(file(u"Beach.png"_s), u"Properties"_s);
        waitForDialog("propertiesDialog");
        save(u"properties"_s);
        key(Qt::Key_Escape);
        waitForNoDialog();

        write(home(u"Music/Letter.odt"_s), "other");
        write(home(u"Music/Notes.md"_s), "other");
        m_operations->copy({url(document(u"Letter.odt"_s)), url(document(u"Notes.md"_s))}, url(home(u"Music"_s)));
        waitForDialog("conflictDialog");
        QTRY_VERIFY(find(u"cancelTask"_s) != nullptr);
        save(u"conflict"_s);
        m_window->setWidth(480);
        save(u"narrow-conflict"_s);
        m_window->setWidth(1080);
        key(Qt::Key_Escape);
        waitForNoDialog();
        QTRY_VERIFY(m_operations->tasks().isEmpty());
        QCOMPARE(read(home(u"Music/Letter.odt"_s)), "other");
        settle();
    }

    void trash()
    {
        m_folder->select(row(u"Notes.md"_s));
        key(Qt::Key_Delete);
        QTRY_VERIFY(find(u"undoButton"_s) != nullptr);
        QTRY_COMPARE(m_folder->count(), Documents - 1);
        settle();
        save(u"trashed"_s);
        show(QUrl(u"trash:/"_s));
        QTRY_VERIFY(row(u"Notes.md"_s) >= 0);
        settle();
        QTest::mouseClick(m_window, Qt::RightButton, {}, centre(file(u"Notes.md"_s)));
        save(u"trash"_s);
        choose(u"Restore"_s);
        QTRY_COMPARE(row(u"Notes.md"_s), -1);
    }

    void narrow()
    {
        m_window->setWidth(480);
        QTRY_VERIFY(find(u"sidebar"_s) == nullptr);
        settle();
        save(u"narrow"_s);
        apptest::click(item(u"placesButton"_s));
        save(u"narrow-places"_s);
        key(Qt::Key_Escape);
        waitForNoDialog();
        apptest::click(item(u"menuButton"_s));
        choose(u"Show as list"_s);
        settle();
        save(u"narrow-list"_s);
    }

private:
    void waitForThumbnail(const QString &name) const
    {
        QTRY_VERIFY_WITH_TIMEOUT(apptest::findItem(file(name),
                                                   [](const QQuickItem *candidate) {
                                                       return candidate->inherits("Thumbnail") &&
                                                              candidate->property("ready").toBool();
                                                   }) != nullptr,
                                 15000);
    }

    /// One picture in light and one in dark mode.
    void save(const QString &name)
    {
        // Longer than the longest movement in the window.
        QTest::qWait(450);
        QTRY_VERIFY(isStill());
        m_theme->setProperty("reducedMotion", true);
        for (const bool dark : {false, true}) {
            m_theme->setProperty("mode", dark ? 2 : 1);
            QTest::qWait(20);
            QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                         "files-"_L1 + name + (dark ? "-dark"_L1 : "-light"_L1)));
        }
        m_theme->setProperty("mode", 1);
        m_theme->setProperty("reducedMotion", false);
    }
};

QTEST_MAIN(TestFilesPictures)
#include "tst_filespictures.moc"
