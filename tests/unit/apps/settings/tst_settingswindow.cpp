#include "appearancewriter.h"
#include "apptest.h"
#include "displaysettings.h"
#include "fakedisplays.h"
#include "launchrequest.h"
#include "shellsettings.h"
#include "windowtest.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QSettings>

using namespace Qt::StringLiterals;
using namespace windowtest;

namespace
{

const QStringList PageIds{u"network"_s, u"bluetooth"_s,    u"sound"_s,   u"power"_s,
                          u"display"_s, u"appearance"_s,   u"desktop"_s, u"notifications"_s,
                          u"input"_s,   u"applications"_s, u"region"_s,  u"about"_s};

} // namespace

/// Drives the real window. System services are mocks on a private bus.
class TestSettingsWindow : public QObject
{
    Q_OBJECT

public:
    explicit TestSettingsWindow(const QString &address)
        : m_mockBus(QDBusConnection::connectToBus(address, u"mocks"_s))
    {
    }

private Q_SLOTS:
    void init()
    {
        QDir(configFolder()).removeRecursively();
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kxkbrc"_s);
        LaunchRequest::instance().set({}, {}, {});
    }

    void opensEveryPageByName()
    {
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        for (const QString &id : PageIds) {
            LaunchRequest::instance().set(id, {}, {});
            Q_EMIT LaunchRequest::instance().activated();
            QCOMPARE(window->property("currentPage").toString(), id);
            QTRY_VERIFY(apptest::findByName(window, id + u"Page"_s) != nullptr);
        }
    }

    /// The shell starts the program with --page.
    void startsWithAPage()
    {
        for (const QString &id :
             {u"network"_s, u"bluetooth"_s, u"sound"_s, u"power"_s, u"display"_s, u"notifications"_s}) {
            LaunchRequest::instance().set(id, {}, {});
            QQmlApplicationEngine engine;
            QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
            QVERIFY(window != nullptr);
            QCOMPARE(window->property("currentPage").toString(), id);
            QTRY_VERIFY(apptest::findByName(window, id + u"Page"_s) != nullptr);
        }
    }

    /// The state on a computer without any of the services.
    void explainsWhatIsMissing()
    {
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        openPage(window, u"display"_s);
        QTRY_VERIFY(apptest::findByName(window, u"displaysUnavailable"_s) != nullptr);
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-display-missing"_s));
        openPage(window, u"region"_s);
        QTRY_VERIFY(apptest::findByName(window, u"timeUnavailable"_s) != nullptr);
        QTRY_VERIFY(apptest::findByName(window, u"localeUnavailable"_s) != nullptr);
        QVERIFY(apptest::findByName(window, u"chooseTimeZone"_s) == nullptr);
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-region-missing"_s));
        openPage(window, u"input"_s);
        QTRY_VERIFY(apptest::findByName(window, u"noPointer"_s) != nullptr);
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-input-missing"_s));
        openPage(window, u"about"_s);
        QTest::qWait(100);
        QVERIFY(apptest::findByName(window, u"renameComputer"_s) == nullptr);
    }

    void changesTheAppearance()
    {
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        openPage(window, u"appearance"_s);
        apptest::click(apptest::findByName(window, u"modeDark"_s));
        QTRY_VERIFY(apptest::findByName(window, u"modeDark"_s)->property("current").toBool());
        QTest::keyClick(window, Qt::Key_Tab);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(apptest::findByName(window, u"modeSystem"_s)->property("current").toBool());

        apptest::click(apptest::findByName(window, u"reducedMotion"_s));
        const auto stored = [] {
            return QSettings(configFolder() + u"/nexus-shell.conf"_s, QSettings::IniFormat)
                .value(u"appearance/reducedMotion"_s)
                .toBool();
        };
        QTRY_VERIFY(stored());
        apptest::click(apptest::findByName(window, u"reducedMotion"_s));
        QTRY_VERIFY(!stored());
    }

    void editsTheDock()
    {
        const ShellSettings shell(configFolder());
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        openPage(window, u"desktop"_s);
        const QStringList before = shell.pinnedApps();
        QVERIFY(before.size() > 2);

        QQuickItem *second = apptest::findByName(window, u"pinned-"_s + before.at(1));
        QVERIFY(second != nullptr);
        second->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(window, Qt::Key_Up, Qt::AltModifier);
        QTRY_COMPARE(shell.pinnedApps().at(0), before.at(1));
        // The row keeps the keyboard, so it can be moved again.
        QVERIFY(second->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Down, Qt::AltModifier);
        QTRY_COMPARE(shell.pinnedApps(), before);
        QTest::keyClick(window, Qt::Key_Delete);
        QTRY_VERIFY(!shell.pinnedApps().contains(before.at(1)));

        apptest::click(apptest::findByName(window, u"pinApplication"_s));
        type(window, u"pictures"_s);
        QTRY_VERIFY(shell.pinnedApps().contains(u"gwenview"_s));

        apptest::click(apptest::findByName(window, u"dockAutoHide"_s));
        QTRY_VERIFY(shell.dockAutoHide());
        QQuickItem *slider = apptest::findByName(window, u"dockIconSize"_s);
        slider->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_COMPARE(shell.dockIconSize(), 52);
    }

    void changesTimeAndName()
    {
        const Mocks mocks(m_mockBus);
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        openPage(window, u"region"_s);
        QTRY_VERIFY(apptest::findByName(window, u"chooseTimeZone"_s) != nullptr);
        settle(window);
        apptest::click(apptest::findByName(window, u"chooseTimeZone"_s));
        QTRY_COMPARE(mocks.time->calls.size(), 1);
        type(window, u"new york"_s);
        QTRY_COMPARE(mocks.time->calls.size(), 2);
        QCOMPARE(mocks.time->calls.at(1).arguments.at(0).toString(), u"America/New_York"_s);

        // The service refuses, so the switch goes back and the page says why.
        settle(window);
        mocks.time->nextError = u"org.freedesktop.DBus.Error.AccessDenied"_s;
        QQuickItem *automatic = apptest::findByName(window, u"automaticTime"_s);
        QVERIFY(automatic->property("checked").toBool());
        apptest::click(automatic);
        QTRY_COMPARE(mocks.time->calls.size(), 3);
        QTRY_VERIFY(apptest::findItem(window->contentItem(), [](QQuickItem *item) {
                        return item->property("text").toString().contains(u"not authorized"_s);
                    }) != nullptr);
        QTRY_VERIFY(automatic->property("checked").toBool());

        openPage(window, u"about"_s);
        QTRY_VERIFY(apptest::findByName(window, u"renameComputer"_s) != nullptr);
        settle(window);
        apptest::click(apptest::findByName(window, u"renameComputer"_s));
        QTRY_VERIFY(apptest::findByName(window, u"computerName"_s) != nullptr);
        QQuickItem *field = apptest::findByName(window, u"computerName"_s);
        QTRY_VERIFY(field->hasActiveFocus());
        field->setProperty("text", u"bad name"_s);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(mocks.host->calls.isEmpty());
        field->setProperty("text", u"studio"_s);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(mocks.host->calls.size(), 1);
    }

    /// KWin's answers to earlier positions must not pull the handle back.
    void dragsThePointerSpeed()
    {
        const Mocks mocks(m_mockBus);
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        openPage(window, u"input"_s);
        QTRY_VERIFY(apptest::findByName(window, u"pointerSpeed"_s) != nullptr);
        settle(window);
        QVERIFY(mocks.kwin->calls.isEmpty());
        QQuickItem *slider = apptest::findByName(window, u"pointerSpeed"_s);
        const auto at = [&](double part) {
            return slider->mapToScene(QPointF(10 + ((slider->width() - 20) * part), slider->height() / 2)).toPoint();
        };
        QTest::mousePress(window, Qt::LeftButton, {}, at(0.6));
        for (int step = 1; step <= 30; ++step) {
            QTest::mouseMove(window, at(0.6 + (step * 0.01)));
            const double here = slider->property("value").toDouble();
            QTest::qWait(10);
            QCOMPARE(slider->property("value").toDouble(), here);
        }
        QTest::mouseRelease(window, Qt::LeftButton, {}, at(0.9));
        const double released = slider->property("value").toDouble();
        QVERIFY(released > 0.7);
        const auto stored = [&] {
            return mocks.kwin->properties[u"/org/kde/KWin/InputDevice/event4"_s]
                .value(u"pointerAcceleration"_s)
                .toDouble();
        };
        QTRY_COMPARE(stored(), released);
        QVERIFY2(mocks.kwin->calls.size() < 25, "every pixel was sent");
        QTest::qWait(900);
        QCOMPARE(slider->property("value").toDouble(), released);
    }

    void editsDisplays()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        QQmlApplicationEngine engine;
        QQuickWindow *window = loadDisplayPage(engine, settings);
        QVERIFY(window != nullptr);
        window->resize(860, 1180);
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-display"_s));

        // Selects the second display, then moves it to the other side.
        apptest::click(apptest::findByName(window, u"display-DP-1"_s));
        QTest::keyClick(window, Qt::Key_Left, Qt::AltModifier);
        QCOMPARE(settings.config().at(0).position, QPoint(1920, 0));
        apptest::click(apptest::findByName(window, u"displayPrimary"_s));
        QVERIFY(settings.config().at(1).primary);
        QTRY_VERIFY(apptest::findByName(window, u"displayApply"_s)->isEnabled());

        // By mouse: far below the other display.
        settle(window);
        QQuickItem *tile = apptest::findByName(window, u"display-DP-1"_s);
        const QPoint start = tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2)).toPoint();
        QTest::mousePress(window, Qt::LeftButton, {}, start);
        for (int step = 1; step <= 10; ++step) {
            QTest::mouseMove(window, start + QPoint(int(tile->width()) * step / 10, 14 * step), 5);
        }
        QTest::mouseRelease(window, Qt::LeftButton, {}, start + QPoint(int(tile->width()), 140));
        QTRY_COMPARE(settings.config().at(1).position, QPoint(0, 1080));

        apptest::click(apptest::findByName(window, u"displayApply"_s));
        QTRY_VERIFY(settings.confirming());
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-display-question"_s));
        apptest::click(apptest::findByName(window, u"dialogCancel"_s));
        QTRY_VERIFY(!settings.confirming());
        QCOMPARE(backend->config, FakeDisplays::two());

        AppearanceWriter(configFolder()).setColorMode(2);
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-display-dark"_s));
        window->resize(480, 1180);
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-display-narrow"_s));
    }

private:
    /// Writes into the search field of an open picker and takes the first hit.
    static void type(QQuickWindow *window, const QString &text)
    {
        QTRY_VERIFY(apptest::findByName(window, u"pickerSearch"_s) != nullptr);
        QTRY_VERIFY(apptest::findByName(window, u"pickerSearch"_s)->hasActiveFocus());
        for (const QChar character : text) {
            QTest::keyClick(window, character.toLatin1());
        }
        settle(window);
        QTest::keyClick(window, Qt::Key_Return);
    }

    static QQuickWindow *loadDisplayPage(QQmlApplicationEngine &engine, DisplaySettings &settings)
    {
        engine.setInitialProperties({{u"settings"_s, QVariant::fromValue(&settings)}});
        engine.loadData("import QtQuick\nimport Nexus.AppKit\nimport Nexus.Settings\n"
                        "AppWindow { id: root; required property DisplaySettings settings\n"
                        "DisplayPage { anchors.fill: parent; settings: root.settings } }");
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        return window != nullptr && QTest::qWaitForWindowActive(window) ? window : nullptr;
    }

    QDBusConnection m_mockBus;
};

int main(int argc, char *argv[])
{
    return windowtest::run<TestSettingsWindow>(argc, argv);
}

#include "tst_settingswindow.moc"
