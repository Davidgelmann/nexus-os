#include "appcatalog.h"
#include "componentservice.h"
#include "iconprovider.h"
#include "shellsettings.h"

#include <KSycoca>

#include <QDir>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

/// Loads the real launcher and uses it with the keyboard and the mouse.
class TestLauncherWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        for (const auto &[variable, folder] :
             {std::pair("XDG_CONFIG_HOME", "config"), std::pair("XDG_STATE_HOME", "state"),
              std::pair("XDG_DATA_HOME", "data"), std::pair("XDG_CACHE_HOME", "cache"), std::pair("HOME", "home")}) {
            QVERIFY(QDir(m_home.path()).mkpath(folder));
            qputenv(variable, m_home.filePath(folder).toLocal8Bit());
        }
        m_engine.addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
        m_engine.loadFromModule("Nexus.Launcher", "Main");
        QCOMPARE(m_engine.rootObjects().size(), 1);
        m_window = qobject_cast<QQuickWindow *>(m_engine.rootObjects().constFirst());
        QVERIFY(m_window != nullptr);
        m_window->resize(1280, 800);
        m_catalog = m_engine.singletonInstance<AppCatalog *>("Nexus.Launcher", "AppCatalog");
        m_settings = m_engine.singletonInstance<ShellSettings *>("Nexus.ShellKit", "ShellSettings");
        // The real applications of this machine must not replace the ones below.
        QObject::disconnect(KSycoca::self(), nullptr, m_catalog, nullptr);
        QList<AppEntry> apps;
        for (int i = 0; i < 40; ++i) {
            AppEntry entry;
            entry.id = QString("app%1").arg(i, 2, 10, QChar(u'0'));
            entry.name = QString("Program %1").arg(i, 2, 10, QChar(u'0'));
            entry.categories = {i % 4 == 0 ? "Game" : "Office"};
            entry.actions = {{.id = "new", .label = "New window", .icon = {}}};
            entry.prepare();
            apps.append(entry);
        }
        m_catalog->setApplications(apps);
    }

    void init()
    {
        ComponentService::instance().Hide();
        QTRY_VERIFY(!m_window->isVisible());
        ComponentService::instance().Show({});
        QVERIFY(QTest::qWaitForWindowActive(m_window));
        QTRY_COMPARE(m_window->property("progress").toReal(), 1.0);
        m_field = m_window->findChild<QQuickItem *>("searchField");
        m_grid = m_window->findChild<QQuickItem *>("appGrid");
        QVERIFY(m_field != nullptr && m_grid != nullptr);
        QVERIFY(m_field->hasActiveFocus());
    }

    void publishesWhetherItIsOpen()
    {
        QCOMPARE(ComponentService::instance().status(), QVariantMap({{"open", true}}));
        ComponentService::instance().Toggle({});
        QCOMPARE(ComponentService::instance().status(), QVariantMap({{"open", false}}));
        QTRY_VERIFY(!m_window->isVisible());
    }

    // KWin closes the window for Alt+F4 and when its screen goes away.
    void opensAgainAfterItWasClosed()
    {
        m_window->close();
        QVERIFY(!m_window->property("open").toBool());
        QTRY_VERIFY(!m_window->isVisible());
        ComponentService::instance().Show({});
        QTRY_VERIFY(m_window->isVisible());
        QVERIFY(m_field->hasActiveFocus());
    }

    void typingWorksEverywhere()
    {
        for (int stop = 0; stop < 3; ++stop) {
            QTest::keyClick(m_window, Qt::Key_Escape);
            ComponentService::instance().Show({});
            for (int i = 0; i < stop; ++i) {
                QTest::keyClick(m_window, Qt::Key_Tab);
            }
            type("pro");
            QCOMPARE(m_field->property("text").toString(), "pro");
            QVERIFY(m_field->hasActiveFocus());
            QTest::keyClick(m_window, Qt::Key_Escape);
            QCOMPARE(m_field->property("text").toString(), "");
            QVERIFY(m_window->property("open").toBool());
        }
    }

    void escapeClearsThenCloses()
    {
        type("program");
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(m_window->property("open").toBool());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!m_window->property("open").toBool());
    }

    void forgetsStateWhenClosed()
    {
        QTest::keyClick(m_window, Qt::Key_Tab);
        QTest::keyClick(m_window, Qt::Key_Right);
        QCOMPARE(m_window->findChild<QQuickItem *>("categoryBar")->property("current").toString(), "office");
        type("program 1");
        ComponentService::instance().Hide();
        // Opened again while it still closes.
        ComponentService::instance().Show({});
        QCOMPARE(m_field->property("text").toString(), "");
        QCOMPARE(m_window->findChild<QQuickItem *>("categoryBar")->property("current").toString(), "");
        QVERIFY(m_field->hasActiveFocus());
    }

    void arrowsMoveInTheGridAndKeepItVisible()
    {
        const int columns = m_grid->property("columns").toInt();
        QCOMPARE(columns, 6);
        QTest::keyClick(m_window, Qt::Key_Down);
        QVERIFY(m_grid->hasActiveFocus());
        QCOMPARE(selected(), "app00");
        QTest::keyClick(m_window, Qt::Key_Right);
        QCOMPARE(selected(), "app01");
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(selected(), "app07");
        // Another category must not leave the old application selected.
        auto *categories = m_window->findChild<QQuickItem *>("categoryBar");
        QMetaObject::invokeMethod(categories, "select", Q_ARG(QString, "office"));
        QCOMPARE(selected(), "app01");
        QMetaObject::invokeMethod(categories, "select", Q_ARG(QString, ""));
        QCOMPARE(selected(), "app00");
        QTest::keyClick(m_window, Qt::Key_End);
        QCOMPARE(selected(), "app39");
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(selected(), "app39");
        // The last tile is drawn inside the grid.
        QTRY_VERIFY(tileIsVisible("Program 39"));
        QTest::keyClick(m_window, Qt::Key_Home);
        QTRY_VERIFY(tileIsVisible("Program 00"));
        QTest::keyClick(m_window, Qt::Key_Up);
        QVERIFY(m_field->hasActiveFocus());
    }

    void mostUsedRowIsReachable()
    {
        m_catalog->recordLaunch("app20");
        m_catalog->recordLaunch("app20");
        m_catalog->recordLaunch("app30");
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(selected(), "app20");
        QTest::keyClick(m_window, Qt::Key_Right);
        QCOMPARE(selected(), "app30");
        QTest::keyClick(m_window, Qt::Key_Right);
        QCOMPARE(selected(), "app00");
        QTest::keyClick(m_window, Qt::Key_Left);
        QCOMPARE(selected(), "app30");
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(selected(), "app01");
        QTest::keyClick(m_window, Qt::Key_Up);
        QCOMPARE(selected(), "app30");
        QTest::keyClick(m_window, Qt::Key_Up);
        QVERIFY(m_field->hasActiveFocus());

        // The button inside the grid must not keep the grid's focus.
        const auto *clear = m_window->findChild<QQuickItem *>("clearUsage");
        for (int i = 0; i < 3; ++i) {
            QTest::keyClick(m_window, Qt::Key_Tab);
        }
        QVERIFY(clear->hasActiveFocus());
        QVERIFY(!m_grid->property("selecting").toBool());
        QTest::keyClick(m_window, Qt::Key_Right);
        QVERIFY(!clear->hasActiveFocus());
        QVERIFY(m_grid->property("selecting").toBool());
        m_field->forceActiveFocus();
        m_catalog->clearUsage();
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(selected(), "app00");
    }

    void menuKeepsProgramsInTheDock()
    {
        const auto *menu = m_window->findChild<QObject *>("appMenu");
        QVERIFY(menu != nullptr);
        // Again and again without waiting, so that it opens while it closes.
        for (int round = 0; round < 6; ++round) {
            const bool pinned = m_settings->isPinned("app05");
            type("05");
            QTest::keyClick(m_window, Qt::Key_Menu);
            QTest::keyClick(m_window, Qt::Key_Escape);
            QTest::keyClick(m_window, Qt::Key_Menu);
            QTRY_VERIFY(menu->property("opened").toBool());
            QTest::keyClick(m_window, Qt::Key_Down);
            QTest::keyClick(m_window, Qt::Key_Down);
            QTest::keyClick(m_window, Qt::Key_Return);
            QCOMPARE(m_settings->isPinned("app05"), !pinned);
            QVERIFY(m_window->property("open").toBool());
            QTest::keyClick(m_window, Qt::Key_Escape);
            QCOMPARE(m_field->property("text").toString(), "");
            QTest::qWait(round * 40);
        }
    }

    void aRestingMouseDoesNotSelect()
    {
        const QPoint second(640, 290);
        QTest::mouseMove(m_window, second);
        type("program");
        QTest::qWait(300);
        auto *results = m_window->findChild<QQuickItem *>("resultList");
        QCOMPARE(currentRow(results), 0);
        QTest::mouseMove(m_window, second + QPoint(3, 0));
        QTest::mouseMove(m_window, second + QPoint(6, 1));
        QTRY_COMPARE(currentRow(results), 1);
    }

    void aMissingProgramShowsAMessage()
    {
        // The catalogue of this test is made up, so KDE knows no such program.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No application"));
        type("program 07");
        QTest::keyClick(m_window, Qt::Key_Return);
        auto *bar = m_window->findChild<QQuickItem *>("messageBar");
        QVERIFY(bar->isVisible());
        QVERIFY(bar->property("text").toString().contains("app07"));
        QVERIFY(m_window->property("open").toBool());
        QCOMPARE(m_catalog->usage("app07"), 0.0);
    }

    void fitsSmallScreens()
    {
        m_window->resize(480, 480);
        QTRY_COMPARE(m_grid->width(), 416.0);
        QCOMPARE(m_grid->property("columns").toInt(), 3);
        QTRY_VERIFY(tileIsVisible("Program 00"));
        m_window->resize(1280, 800);
    }

private:
    void type(const char *text)
    {
        for (const char *letter = text; *letter != '\0'; ++letter) {
            QTest::keyClick(m_window, *letter);
        }
    }

    QString selected() const { return m_grid->property("selectedApp").toString(); }

    static int currentRow(const QQuickItem *results)
    {
        const QList<QQuickItem *> children = results->childItems();
        for (const QQuickItem *child : children) {
            if (child->inherits("QQuickListView")) {
                return child->property("currentIndex").toInt();
            }
        }
        return -2;
    }

    bool tileIsVisible(const QString &name) const { return tileIsVisible(m_grid, name); }

    bool tileIsVisible(const QQuickItem *parent, const QString &name) const
    {
        const QList<QQuickItem *> children = parent->childItems();
        for (const QQuickItem *child : children) {
            if (child->property("name").toString() == name && child->property("reveal").isValid()) {
                const QRectF area = child->mapRectToItem(m_grid, QRectF(QPointF(), child->size()));
                if (child->isVisible() && area.top() >= -1 && area.bottom() <= m_grid->height() + 1) {
                    return true;
                }
            }
            if (tileIsVisible(child, name)) {
                return true;
            }
        }
        return false;
    }

    QTemporaryDir m_home;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    AppCatalog *m_catalog = nullptr;
    ShellSettings *m_settings = nullptr;
    QQuickItem *m_field = nullptr;
    QQuickItem *m_grid = nullptr;
};

QTEST_MAIN(TestLauncherWindow)
#include "tst_launcherwindow.moc"
