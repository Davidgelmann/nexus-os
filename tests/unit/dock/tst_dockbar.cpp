#include "dockmodel.h"
#include "faketasks.h"
#include "taskicon.h"

#include <QGuiApplication>
#include <QMimeData>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>

using namespace Qt::StringLiterals;
using Tasks = TaskManager::AbstractTasksModel;

/// Loads the visible dock without a compositor and uses it with a mouse.
class TestDockBar : public QObject
{
    Q_OBJECT

private:
    static constexpr int Width = 1000;

    std::unique_ptr<FakeTasks> m_tasks;
    std::unique_ptr<DockModel> m_model;
    std::unique_ptr<QQuickView> m_view;

    [[nodiscard]] QQuickItem *bar() const { return m_view->rootObject(); }

    void load(const QVariantMap &properties = {})
    {
        m_view = std::make_unique<QQuickView>();
        QVariantMap initial{{u"dockModel"_s, QVariant::fromValue(m_model.get())}};
        initial.insert(properties);
        m_view->setInitialProperties(initial);
        m_view->setResizeMode(QQuickView::SizeRootObjectToView);
        m_view->resize(Width, 200);
        m_view->loadFromModule("Nexus.Dock", "DockBar");
        QCOMPARE(m_view->status(), QQuickView::Ready);
        m_view->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    }

    /// Centre of a slot, where 0 is the launcher button.
    [[nodiscard]] QPoint slot(int number) const
    {
        double position = 0;
        QMetaObject::invokeMethod(bar(), "slotPosition", Q_RETURN_ARG(double, position), Q_ARG(int, number));
        const int icon = bar()->property("fittingIconSize").toInt();
        return {Width / 2 + int(position) + icon / 2, 200 - 40};
    }

private Q_SLOTS:
    void init()
    {
        m_tasks = std::make_unique<FakeTasks>();
        m_tasks->addLauncher(u"a"_s);
        m_tasks->addLauncher(u"b"_s);
        m_tasks->addWindow(u"c"_s, u"C"_s);
        m_model = std::make_unique<DockModel>(m_tasks.get(), m_tasks.get());
        m_model->setPinnedApps({u"a"_s, u"b"_s});
    }
    void cleanup()
    {
        m_view.reset();
        m_model.reset();
        m_tasks.reset();
    }

    void testButtons()
    {
        load();
        QSignalSpy launcher(bar(), SIGNAL(launcherRequested()));
        QSignalSpy menu(bar(), SIGNAL(menuRequested(QString, double)));
        QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, slot(0));
        QCOMPARE(launcher.count(), 1);
        QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, slot(1));
        QTest::mouseClick(m_view.get(), Qt::MiddleButton, {}, slot(3));
        QCOMPARE(m_tasks->requests, (QStringList{u"activate: a"_s, u"new: C"_s}));
        QTest::mouseClick(m_view.get(), Qt::RightButton, {}, slot(2));
        QCOMPARE(menu.count(), 1);
        QCOMPARE(menu.first().first().toString(), u"b"_s);
        // Beside the dock.
        QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, {50, 160});
        QCOMPARE(launcher.count(), 1);
        QCOMPARE(m_tasks->requests.size(), 2);
    }

    void testDragReorders()
    {
        QSignalSpy edited(m_model.get(), &DockModel::pinnedAppsEdited);
        load();
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, slot(1));
        for (int x = slot(1).x(); x <= slot(2).x(); x += 4) {
            QTest::mouseMove(m_view.get(), {x, slot(1).y()});
        }
        QTest::mouseMove(m_view.get(), slot(2));
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, slot(2));
        QCOMPARE(edited.count(), 1);
        QCOMPARE(edited.first().first().toStringList(), (QStringList{u"b"_s, u"a"_s}));
        // It was not a click.
        QCOMPARE(m_tasks->requests, QStringList{});
    }

    void testFilesCanBeDropped()
    {
        load();
        QMimeData files;
        files.setUrls({QUrl(u"file:///tmp/x"_s)});
        const auto drop = [this](const QMimeData &data, const QPoint &position) {
            QDragEnterEvent enter(position, Qt::CopyAction, &data, Qt::LeftButton, {});
            QCoreApplication::sendEvent(m_view.get(), &enter);
            QDragMoveEvent move(position, Qt::CopyAction, &data, Qt::LeftButton, {});
            QCoreApplication::sendEvent(m_view.get(), &move);
            QDropEvent event(position, Qt::CopyAction, &data, Qt::LeftButton, {});
            QCoreApplication::sendEvent(m_view.get(), &event);
        };
        drop(files, slot(2));
        QCOMPARE(m_tasks->requests, QStringList{u"open file:///tmp/x: b"_s});
        drop(files, slot(0));
        QMimeData text;
        text.setText(u"text"_s);
        drop(text, slot(2));
        QCOMPARE(m_tasks->requests.size(), 1);
    }

    void testIconsShrinkToFit()
    {
        load({{u"preferredIconSize"_s, 64}});
        QCOMPARE(bar()->property("fittingIconSize").toInt(), 64);
        for (int i = 0; i < 25; ++i) {
            m_tasks->addWindow(u"app%1"_s.arg(i), u"window"_s);
        }
        QTRY_COMPARE(m_model->runningCount(), 26);
        QVERIFY(bar()->property("fittingIconSize").toInt() < 64);
        QVERIFY(bar()->property("restingWidth").toReal() < Width);
    }

    void testAutoHide()
    {
        load({{u"autoHide"_s, true}});
        QTRY_COMPARE(bar()->property("slideOffset").toReal(), bar()->property("slideDistance").toReal());
        QTest::mouseMove(m_view.get(), {Width / 2, 199});
        QTRY_COMPARE(bar()->property("slideOffset").toReal(), 0.0);
        QTest::mouseMove(m_view.get(), {Width / 2, 5});
        QTRY_COMPARE(bar()->property("slideOffset").toReal(), bar()->property("slideDistance").toReal());
        QMetaObject::invokeMethod(bar(), "peek");
        QTRY_COMPARE(bar()->property("slideOffset").toReal(), 0.0);
    }

    void testDockStaysAfterItsMenu()
    {
        load({{u"autoHide"_s, true}, {u"menuOpen"_s, true}});
        // The pointer went to the menu long ago.
        QTest::qWait(700);
        QCOMPARE(bar()->property("slideOffset").toReal(), 0.0);
        bar()->setProperty("menuOpen", false);
        // The pointer may be on the dock, so it must not start to hide.
        QVERIFY(bar()->property("shown").toBool());
        QTRY_VERIFY(!bar()->property("shown").toBool());
    }

    void testTooltipFollowsTheEntries()
    {
        load();
        QTest::mouseMove(m_view.get(), slot(1));
        const auto *tooltip = bar()->findChild<QQuickItem *>(u"dockTooltip"_s);
        QVERIFY(tooltip != nullptr);
        QTRY_VERIFY(tooltip->property("open").toBool());
        QCOMPARE(tooltip->property("text").toString(), u"a"_s);
        m_model->setPinnedApps({u"b"_s, u"a"_s});
        QCOMPARE(tooltip->property("text").toString(), u"b"_s);
        QCOMPARE(tooltip->property("shownText").toString(), u"b"_s);
    }

    void testHiddenDockIsAtRest()
    {
        load({{u"autoHide"_s, true}});
        QCOMPARE(m_tasks->requests.size(), 0);
        QStandardItem *window = m_tasks->item(2);
        window->setData(true, Tasks::IsDemandingAttention);
        QTRY_VERIFY(bar()->property("peeking").toBool());
        QTRY_COMPARE(bar()->property("slideOffset").toReal(), 0.0);
        QTRY_COMPARE_WITH_TIMEOUT(bar()->property("slideOffset").toReal(), bar()->property("slideDistance").toReal(),
                                  6000);
        QTest::qWait(1500); // The hop that was going on.
        const QSignalSpy frames(m_view.get(), &QQuickWindow::frameSwapped);
        QTest::qWait(3000);
        QCOMPARE(frames.count(), 0);
    }

    void testGeometryIsPublished()
    {
        load();
        QTRY_VERIFY(m_tasks->published.contains(u"C"_s));
        m_tasks->published.clear();
        m_tasks->addWindow(u"d"_s, u"D"_s);
        QTRY_VERIFY(m_tasks->published.contains(u"D"_s));
        // The new entry pushed the other one aside.
        QTRY_VERIFY(m_tasks->published.contains(u"C"_s));
    }

    void testIconRendering()
    {
        QPixmap wide(20, 10);
        wide.fill(Qt::black);
        const QImage plain = TaskIcon::render(QIcon(wide), 40);
        QCOMPARE(plain.size(), QSize(40, 40));
        QCOMPARE(plain.pixelColor(20, 20), QColor(Qt::black));
        QCOMPARE(plain.pixelColor(20, 2).alpha(), 0);
        QCOMPARE(TaskIcon::render(QIcon(wide), 40, Qt::white).pixelColor(20, 20), QColor(Qt::white));
        // Colourful pictures keep their colours.
        wide.fill(Qt::red);
        QCOMPARE(TaskIcon::render(QIcon(wide), 40, Qt::white).pixelColor(20, 20), QColor(Qt::red));
        QCOMPARE(TaskIcon::render({}, 40).size(), QSize(40, 40));
    }
};

int main(int argc, char *argv[])
{
    const FakeApplications applications;
    QGuiApplication app(argc, argv);
    TestDockBar test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dockbar.moc"
