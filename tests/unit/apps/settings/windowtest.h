#pragma once

#include "apptest.h"
#include "mockobject.h"
#include "mockservices.h"
#include "sampleapplications.h"

#include <QGuiApplication>

/// What the tests of the whole window share. System services are mocks on a
/// private bus.
namespace windowtest
{

using namespace Qt::StringLiterals;

inline QVariantMap pointerDevice(const QString &name, bool touchpad)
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

/// What the desktop and systemd offer in a running session.
struct Mocks {
    explicit Mocks(const QDBusConnection &bus)
        : time(std::make_unique<MockObject>(bus, u"org.freedesktop.timedate1"_s, u"/org/freedesktop/timedate1"_s))
        , locale(std::make_unique<MockObject>(bus, u"org.freedesktop.locale1"_s, u"/org/freedesktop/locale1"_s))
        , host(std::make_unique<MockObject>(bus, u"org.freedesktop.hostname1"_s, u"/org/freedesktop/hostname1"_s))
        , kwin(std::make_unique<MockObject>(bus, u"org.kde.KWin"_s, u"/org/kde/KWin/InputDevice"_s))
    {
        time->properties[u"/org/freedesktop/timedate1"_s] = {
            {u"Timezone"_s, u"Europe/Berlin"_s}, {u"NTP"_s, true}, {u"CanNTP"_s, true}, {u"NTPSynchronized"_s, true}};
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

inline QString configFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nexus-os"_s;
}

inline void openPage(QQuickWindow *window, const QString &id)
{
    window->setProperty("currentPage", id);
}

/// Lets animations and answers of services finish.
inline void settle(QQuickWindow *window)
{
    window->requestUpdate();
    QTest::qWait(550);
}

template <typename Test>
int run(int argc, char *argv[])
{
    const apptest::TemporaryHome home;
    const PrivateBus bus;
    // systemd's services are looked up on the system bus.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", bus.address().toUtf8());
    const QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationVersion(u"0.1.0-dev"_s);
    nexus::ensureIconTheme();
    installSampleApplications();
    Test test(bus.address());
    return QTest::qExec(&test, argc, argv);
}

} // namespace windowtest
