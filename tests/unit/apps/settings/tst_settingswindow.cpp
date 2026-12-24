#include "appearancewriter.h"
#include "apptest.h"
#include "displaysettings.h"
#include "fakedisplays.h"
#include "launchrequest.h"
#include "mockobject.h"
#include "mockservices.h"
#include "sampleapplications.h"
#include "shellsettings.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QSettings>

using namespace Qt::StringLiterals;

namespace
{

const QStringList PageIds{u"network"_s, u"bluetooth"_s,    u"sound"_s,   u"power"_s,
                          u"display"_s, u"appearance"_s,   u"desktop"_s, u"notifications"_s,
                          u"input"_s,   u"applications"_s, u"region"_s,  u"about"_s};

QVariantMap pointerDevice(const QString &name, bool touchpad)
{
    return {{u"name"_s, name},
            {u"pointer"_s, true},
            {u"touchpad"_s, touchpad},
            {u"supportsPointerAcceleration"_s, true},
            {u"pointerAcceleration"_s, 0.2},
            {u"supportsPointerAccelerationProfileFlat"_s, !touchpad},
            {u"supportsPointerAccelerationProfileAdaptive"_s, !touchpad},
            {u"pointerAccelerationProfileFlat"_s, false},
            {u"pointerAccelerationProfileAdaptive"_s, true},
            {u"supportsNaturalScroll"_s, true},
            {u"naturalScroll"_s, touchpad},
            {u"supportsLeftHanded"_s, !touchpad},
            {u"leftHanded"_s, false},
            {u"supportsDisableWhileTyping"_s, touchpad},
            {u"disableWhileTyping"_s, true},
            {u"tapFingerCount"_s, touchpad ? 3 : 0},
            {u"tapToClick"_s, true}};
}

} // namespace

/// Drives the real window. System services are mocks on a private bus.
class TestSettingsWindow : public QObject
{
    Q_OBJECT

public:
    explicit TestSettingsWindow(const QString &address)
        : m_address(address)
        , m_mockBus(QDBusConnection::connectToBus(address, u"mocks"_s))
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

    void rendersPages()
    {
        const Mocks mocks(m_mockBus);
        MockServices nexus(m_address);
        nexus.load(u"Hardware"_s,
                   {{u"Summary"_s, QVariantMap{{u"vendor"_s, u"Example"_s},
                                               {u"model"_s, u"Notebook 14"_s},
                                               {u"cpuModel"_s, u"AMD Ryzen 7 7840U"_s},
                                               {u"memoryBytes"_s, qulonglong(16) << 30},
                                               {u"kernel"_s, u"7.0.0-22-generic"_s}}},
                    {u"Devices"_s, QVariant::fromValue(Dictionaries{{{u"id"_s, u"1"_s},
                                                                     {u"class"_s, u"gpu"_s},
                                                                     {u"vendor"_s, u"AMD"_s},
                                                                     {u"model"_s, u"Radeon 780M"_s}}})}});
        QVERIFY(nexus.start());
        ShellSettings(configFolder())
            .setPinnedApps({u"dolphin"_s, u"firefox"_s, u"konsole"_s, u"kate"_s, u"org.example.Removed"_s});
        writeLayouts();

        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        AppearanceWriter writer(configFolder());
        const QStringList pages = PageIds.mid(5);
        for (const auto &[mode, name, size] :
             {std::tuple{1, u""_s, QSize(1080, 720)}, std::tuple{2, u"-dark"_s, QSize(1080, 720)},
              std::tuple{2, u"-narrow"_s, QSize(480, 900)}}) {
            QVERIFY(writer.setColorMode(mode));
            window->resize(size);
            for (const QString &page : pages) {
                openPage(window, page);
                settle(window);
                QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-"_s + page + name));
                QQuickItem *flickable = apptest::findByName(window, page + u"Page"_s);
                const double hidden = flickable->property("contentHeight").toDouble() - flickable->height();
                if (hidden > 1) {
                    flickable->setProperty("contentY", hidden);
                    settle(window);
                    QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-"_s + page + name + u"-end"_s));
                    flickable->setProperty("contentY", 0);
                }
            }
        }
        window->resize(1080, 720);
        openPage(window, u"input"_s);
        settle(window);
        apptest::click(apptest::findByName(window, u"addLayout"_s));
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-picker-dark"_s));
        QTest::keyClick(window, Qt::Key_Escape);
        openPage(window, u"about"_s);
        settle(window);
        apptest::click(apptest::findByName(window, u"renameComputer"_s));
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-rename-dark"_s));
    }

private:
    /// What the desktop and systemd offer in a running session.
    struct Mocks {
        explicit Mocks(const QDBusConnection &bus)
            : time(std::make_unique<MockObject>(bus, u"org.freedesktop.timedate1"_s, u"/org/freedesktop/timedate1"_s))
            , locale(std::make_unique<MockObject>(bus, u"org.freedesktop.locale1"_s, u"/org/freedesktop/locale1"_s))
            , host(std::make_unique<MockObject>(bus, u"org.freedesktop.hostname1"_s, u"/org/freedesktop/hostname1"_s))
            , kwin(std::make_unique<MockObject>(bus, u"org.kde.KWin"_s, u"/org/kde/KWin/InputDevice"_s))
        {
            time->properties[u"/org/freedesktop/timedate1"_s] = {{u"Timezone"_s, u"Europe/Berlin"_s},
                                                                 {u"NTP"_s, true},
                                                                 {u"CanNTP"_s, true},
                                                                 {u"NTPSynchronized"_s, true}};
            time->results[u"ListTimezones"_s] = QStringList{u"America/New_York"_s, u"Europe/Berlin"_s, u"UTC"_s};
            locale->properties[u"/org/freedesktop/locale1"_s] = {
                {u"Locale"_s, QStringList{u"LANG=en_US.UTF-8"_s, u"LC_TIME=de_DE.UTF-8"_s}}};
            host->properties[u"/org/freedesktop/hostname1"_s] = {{u"StaticHostname"_s, u"nexus-laptop"_s}};
            kwin->properties[u"/org/kde/KWin/InputDevice"_s] = {
                {u"devicesSysNames"_s, QStringList{u"event4"_s, u"event5"_s}}};
            kwin->properties[u"/org/kde/KWin/InputDevice/event4"_s] = pointerDevice(u"Example Wireless Mouse"_s, false);
            kwin->properties[u"/org/kde/KWin/InputDevice/event5"_s] = pointerDevice(u"Example Touchpad"_s, true);
        }

        std::unique_ptr<MockObject> time;
        std::unique_ptr<MockObject> locale;
        std::unique_ptr<MockObject> host;
        std::unique_ptr<MockObject> kwin;
    };

    static QString configFolder()
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nexus-os"_s;
    }

    static void writeLayouts()
    {
        QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kxkbrc"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[Layout]\nUse=true\nLayoutList=us,de\nVariantList=,nodeadkeys\n");
    }

    static void openPage(QQuickWindow *window, const QString &id) { window->setProperty("currentPage", id); }

    /// Lets animations and answers of services finish.
    static void settle(QQuickWindow *window)
    {
        window->requestUpdate();
        QTest::qWait(550);
    }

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

    QString m_address;
    QDBusConnection m_mockBus;
};

int main(int argc, char *argv[])
{
    const apptest::TemporaryHome home;
    const PrivateBus bus;
    // systemd's services are looked up on the system bus.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", bus.address().toUtf8());
    const QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationVersion(u"0.1.0-dev"_s);
    nexus::ensureIconTheme();
    installSampleApplications();
    TestSettingsWindow test(bus.address());
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settingswindow.moc"
