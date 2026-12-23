#include "apptest.h"
#include "launchrequest.h"

#include <QQmlComponent>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto TestWindow = R"(
import QtQuick
import Nexus.UI
import Nexus.AppKit

SidebarWindow {
    id: root

    property string triggered
    property int accepted: 0

    heading: "Test"
    pages: [{ id: "one", label: "One", symbol: "go-home-symbolic" }, { id: "two", label: "Two" }]

    NexusPage {
        title: "One"

        NexusCard {
            NexusButton { objectName: "opener"; text: "Open"; onClicked: dialog.show() }
            NexusTextField { objectName: "field"; placeholderText: "Name" }
            NexusSlider { accessibleName: "Level"; value: 0.4 }
            NexusProgressBar { value: 0.6 }
            NexusListItem { objectName: "row"; text: "Row"; subtitle: "Details"; symbol: "folder-symbolic"
                onClicked: menu.popup(this, 10, 10) }
            NexusSelect { objectName: "select"; options: [{ value: 5, label: "Five" }, { value: 7, label: "Seven" }]
                currentValue: 5; onSelected: value => currentValue = value }
            SettingRow { text: "Setting"; description: "Explains it"; NexusButton { text: "Change" } }
            MessageBanner { text: "Something failed"; error: true }
        }
        NexusDialog { id: dialog; objectName: "dialog"; title: "Sure?"; text: "It is gone then."; destructive: true
            onAccepted: root.accepted += 1 }
        NexusMenu { id: menu; objectName: "menu"
            entries: [{ id: "a", label: "Alpha", enabled: false }, { separator: true }, { id: "b", label: "Beta" }]
            onTriggered: id => root.triggered = id }
    }
    EmptyState { title: "Nothing here" }
}
)";

} // namespace

/// The shared window, dialogs and menus.
class TestAppKit : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        m_engine.addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
        LaunchRequest::instance().set(u"two"_s, {}, {});
        m_engine.loadData(TestWindow, QUrl(u"file:///Test.qml"_s));
        QCOMPARE(m_engine.rootObjects().size(), 1);
        m_window = qobject_cast<QQuickWindow *>(m_engine.rootObjects().constFirst());
        QVERIFY(m_window != nullptr);
        QVERIFY(QTest::qWaitForWindowActive(m_window));
        QCOMPARE(m_window->property("currentPage").toString(), "two");
        m_window->setProperty("currentPage", u"one"_s);
        QTRY_VERIFY(item("pages")->property("settled").toBool());
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"appkit"_s));
    }

    void requestOpensPage()
    {
        LaunchRequest::instance().set(u"two"_s, {}, {});
        Q_EMIT LaunchRequest::instance().activated();
        QCOMPARE(m_window->property("currentPage").toString(), "two");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unknown page"));
        LaunchRequest::instance().set(u"nowhere"_s, {}, {});
        Q_EMIT LaunchRequest::instance().activated();
        QCOMPARE(m_window->property("currentPage").toString(), "two");
        QTest::keyClick(m_window, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(m_window->property("currentPage").toString(), "one");
        QTRY_VERIFY(item("pages")->property("settled").toBool());
    }

    void dialogKeepsFocusAndGivesItBack()
    {
        QQuickItem *opener = item("opener");
        opener->forceActiveFocus();
        QTest::keyClick(m_window, Qt::Key_Return);
        QVERIFY(m_window->findChild<QObject *>("dialog")->property("open").toBool());
        // Return must not confirm a deletion by accident.
        QTRY_COMPARE(m_window->activeFocusItem(), item("dialogCancel"));
        QTest::keyClick(m_window, Qt::Key_Tab);
        QCOMPARE(m_window->activeFocusItem(), item("dialogConfirm"));
        QTest::keyClick(m_window, Qt::Key_Tab);
        QCOMPARE(m_window->activeFocusItem(), item("dialogCancel"));
        QTRY_COMPARE(m_window->findChild<QQuickItem *>("dialog")->opacity(), 1.0);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"appkit-dialog"_s));
        QTest::keyClick(m_window, Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(m_window->property("currentPage").toString(), "one");
        QTest::keyClick(m_window, Qt::Key_Escape);
        QCOMPARE(m_window->property("accepted").toInt(), 0);
        QCOMPARE(m_window->activeFocusItem(), opener);

        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_COMPARE(m_window->activeFocusItem(), item("dialogCancel"));
        QTRY_COMPARE(item("dialogConfirm")->isEnabled(), true);
        apptest::click(item("dialogConfirm"));
        QCOMPARE(m_window->property("accepted").toInt(), 1);
        QCOMPARE(m_window->activeFocusItem(), opener);
    }

    void menuSkipsDisabledEntries()
    {
        apptest::click(item("row"));
        QTest::keyClick(m_window, Qt::Key_Return);
        QCOMPARE(m_window->property("triggered").toString(), "b");
        QVERIFY(!m_window->findChild<QObject *>("menu")->property("open").toBool());
    }

    void selectReportsValue()
    {
        QQuickItem *select = item("select");
        select->forceActiveFocus();
        QTest::keyClick(m_window, Qt::Key_Return);
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Return);
        QCOMPARE(select->property("currentValue").toInt(), 7);
        QCOMPARE(select->property("text").toString(), "Seven");
    }

private:
    QQuickItem *item(const QString &name) { return apptest::findByName(m_window, name); }

    const apptest::TemporaryHome m_home;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
};

QTEST_MAIN(TestAppKit)
#include "tst_appkit.moc"
