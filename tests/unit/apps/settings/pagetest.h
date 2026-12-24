#pragma once

#include "apptest.h"
#include "mockservices.h"

#include <QGuiApplication>

/// What the NEXUS services report on a notebook with everything in use.
namespace samples
{

using namespace Qt::StringLiterals;

inline QVariantMap accessPoint(const QString &ssid, uchar strength, const QString &security, bool active, bool saved)
{
    return {{u"ssid"_s, ssid},         {u"strength"_s, QVariant::fromValue(strength)},
            {u"security"_s, security}, {u"frequency"_s, 5180U},
            {u"active"_s, active},     {u"saved"_s, saved}};
}

inline QVariantMap connection(const QString &uuid, const QString &name, const QString &type, bool active,
                              bool autoconnect, const QString &device)
{
    return {{u"uuid"_s, uuid},     {u"name"_s, name},     {u"type"_s, type},
            {u"active"_s, active}, {u"device"_s, device}, {u"autoconnect"_s, autoconnect}};
}

inline QVariantMap networkDevice(const QString &name, const QString &type, const QString &state,
                                 const QString &hardware, const QStringList &addresses)
{
    return {{u"name"_s, name},
            {u"type"_s, type},
            {u"state"_s, state},
            {u"hardwareAddress"_s, hardware},
            {u"addresses"_s, addresses}};
}

inline Dictionaries accessPoints()
{
    return {accessPoint(u"Home 5G"_s, 92, u"wpa3"_s, true, true),
            accessPoint(u"Neighbour"_s, 71, u"wpa"_s, false, false),
            accessPoint(u"Office"_s, 64, u"wpa"_s, false, true),
            accessPoint(u"eduroam"_s, 45, u"enterprise"_s, false, false),
            accessPoint(u"Cafe on the corner"_s, 33, u"none"_s, false, false),
            accessPoint(u"Old printer"_s, 12, u"wep"_s, false, false)};
}

inline QVariantMap networkState()
{
    return {{u"Available"_s, true},
            {u"State"_s, u"connected"_s},
            {u"Connectivity"_s, u"full"_s},
            {u"PrimaryType"_s, u"wifi"_s},
            {u"PrimaryName"_s, u"Home 5G"_s},
            {u"PrimaryStrength"_s, QVariant::fromValue<uchar>(92)},
            {u"NetworkingEnabled"_s, true},
            {u"WifiAvailable"_s, true},
            {u"WifiEnabled"_s, true},
            {u"AccessPoints"_s, QVariant::fromValue(accessPoints())},
            {u"Connections"_s, QVariant::fromValue(Dictionaries{
                                   connection(u"u-home"_s, u"Home 5G"_s, u"wifi"_s, true, true, u"wlp2s0"_s),
                                   connection(u"u-office"_s, u"Office"_s, u"wifi"_s, false, true, {}),
                                   connection(u"u-hotel"_s, u"Hotel Miramar"_s, u"wifi"_s, false, false, {}),
                                   connection(u"u-wired"_s, u"Wired connection 1"_s, u"ethernet"_s, false, true, {}),
                                   connection(u"u-vpn"_s, u"Company VPN"_s, u"vpn"_s, true, false, u"tun0"_s)})},
            {u"Devices"_s, QVariant::fromValue(Dictionaries{
                               networkDevice(u"wlp2s0"_s, u"wifi"_s, u"connected"_s, u"3C:58:C2:11:9A:0E"_s,
                                             {u"192.168.178.42/24"_s, u"fe80::9c1b:52ff:fe4a:77d0/64"_s}),
                               networkDevice(u"enp1s0"_s, u"ethernet"_s, u"unavailable"_s, u"3C:58:C2:11:9A:0F"_s, {}),
                               networkDevice(u"lo"_s, u"loopback"_s, u"connected"_s, {}, {u"127.0.0.1/8"_s})})}};
}

inline QVariantMap bluetoothDevice(const QString &address, const QString &name, const QString &icon, bool paired,
                                   bool connected, int battery)
{
    return {{u"address"_s, address}, {u"name"_s, name},
            {u"icon"_s, icon},       {u"paired"_s, paired},
            {u"trusted"_s, paired},  {u"connected"_s, connected},
            {u"battery"_s, battery}, {u"rssi"_s, QVariant::fromValue<short>(-60)}};
}

inline QVariantMap bluetoothState()
{
    return {{u"Available"_s, true},
            {u"Enabled"_s, true},
            {u"Discoverable"_s, false},
            {u"Discovering"_s, true},
            {u"Devices"_s,
             QVariant::fromValue(Dictionaries{
                 bluetoothDevice(u"AA:00:00:00:00:01"_s, u"WH-1000XM5"_s, u"audio-headset"_s, true, true, 80),
                 bluetoothDevice(u"AA:00:00:00:00:02"_s, u"MX Master 3S"_s, u"input-mouse"_s, true, false, -1),
                 bluetoothDevice(u"BB:00:00:00:00:03"_s, u"BB-00-00-00-00-03"_s, {}, false, false, -1),
                 bluetoothDevice(u"BB:00:00:00:00:04"_s, u"Pixel 9"_s, u"phone"_s, false, false, -1),
                 bluetoothDevice(u"BB:00:00:00:00:05"_s, u"Keychron K3"_s, u"input-keyboard"_s, false, false, -1)})}};
}

inline QVariantMap soundDevice(uint id, const QString &name, const QString &description, double volume, bool isDefault)
{
    return {{u"id"_s, id},         {u"name"_s, name},   {u"description"_s, description},
            {u"volume"_s, volume}, {u"muted"_s, false}, {u"default"_s, isDefault}};
}

inline QVariantMap soundStream(uint id, const QString &application, const QString &icon, const QString &title,
                               const QString &direction, const QString &device, double volume)
{
    return {{u"id"_s, id},
            {u"application"_s, application},
            {u"icon"_s, icon},
            {u"title"_s, title},
            {u"direction"_s, direction},
            {u"device"_s, device},
            {u"volume"_s, volume},
            {u"muted"_s, false}};
}

inline Dictionaries soundStreams()
{
    return {soundStream(71, u"Firefox"_s, u"firefox"_s, u"A long talk about the history of glass - YouTube"_s,
                        u"playback"_s, u"alsa_output.pci"_s, 0.8),
            soundStream(72, u"Calls"_s, {}, {}, u"capture"_s, u"alsa_input.pci"_s, 1.0)};
}

inline QVariantMap audioState()
{
    return {{u"Available"_s, true},
            {u"Outputs"_s,
             QVariant::fromValue(Dictionaries{soundDevice(51, u"alsa_output.pci"_s, u"Built-in speakers"_s, 0.45, true),
                                              soundDevice(52, u"bluez_output.aa"_s, u"WH-1000XM5"_s, 0.6, false)})},
            {u"Inputs"_s, QVariant::fromValue(
                              Dictionaries{soundDevice(61, u"alsa_input.pci"_s, u"Built-in microphone"_s, 0.7, true)})},
            {u"Streams"_s, QVariant::fromValue(soundStreams())},
            {u"Volume"_s, 0.45},
            {u"Muted"_s, false},
            {u"InputVolume"_s, 0.7},
            {u"InputMuted"_s, false}};
}

inline QVariantMap battery(const QString &id, const QString &kind, const QString &model, double percentage,
                           const QString &state, bool system)
{
    return {{u"id"_s, id},       {u"kind"_s, kind},    {u"model"_s, model}, {u"percentage"_s, percentage},
            {u"state"_s, state}, {u"system"_s, system}};
}

inline QVariantMap powerState()
{
    return {{u"Available"_s, true},
            {u"HasBattery"_s, true},
            {u"OnBattery"_s, true},
            {u"Percentage"_s, 63.4},
            {u"State"_s, u"discharging"_s},
            {u"SecondsToEmpty"_s, qlonglong(3 * 3600 + 20 * 60)},
            {u"SecondsToFull"_s, qlonglong(0)},
            {u"Devices"_s, QVariant::fromValue(Dictionaries{
                               battery(u"BAT0"_s, u"battery"_s, u"DELL 7VKV9"_s, 63.4, u"discharging"_s, true),
                               battery(u"mouse"_s, u"mouse"_s, u"MX Master 3S"_s, 85, u"discharging"_s, false),
                               battery(u"headset"_s, u"headset"_s, {}, 9, u"unknown"_s, false)})},
            {u"Profile"_s, u"balanced"_s},
            {u"Profiles"_s, QStringList{u"power-saver"_s, u"balanced"_s, u"performance"_s}},
            {u"HasBacklight"_s, true},
            {u"Brightness"_s, 0.7},
            {u"Actions"_s, QStringList{u"suspend"_s}}};
}

} // namespace samples

/// Shows one page at a time against services with the contract's types.
class PageTest : public QObject
{
    Q_OBJECT

public:
    explicit PageTest(MockServices &services)
        : m_services(services)
    {
    }

protected:
    /// Loads one page in an application window.
    void open(const QString &page, QSize size = {1080, 720})
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
        const QString source = QStringLiteral("import QtQuick\nimport Nexus.AppKit\nimport Nexus.Settings\n"
                                              "AppWindow { width: %1; height: %2; %3 { anchors.fill: parent } }");
        m_engine->loadData(source.arg(size.width()).arg(size.height()).arg(page).toUtf8(),
                           QUrl(QStringLiteral("qrc:/test/Page.qml")));
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().value(0));
        if (m_window == nullptr) {
            qFatal("%s could not be loaded", qPrintable(page));
        }
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }
    void setMode(int mode) const
    {
        m_engine->singletonInstance<QObject *>("Nexus.UI", "Theme")->setProperty("mode", mode);
    }
    [[nodiscard]] QQuickItem *item(const QString &name) const { return apptest::findByName(m_window, name); }
    [[nodiscard]] QQuickItem *inside(const QString &parent, const QString &name) const
    {
        return apptest::findItem(item(parent), [&](QQuickItem *child) { return child->objectName() == name; });
    }
    [[nodiscard]] QString text(const QString &name) const
    {
        const QQuickItem *found = item(name);
        return found == nullptr ? QString() : found->property("text").toString();
    }
    /// Scrolls the page so that the item can be clicked, then clicks it.
    void press(QQuickItem *target) const
    {
        QVERIFY(target != nullptr);
        QVERIFY(target->isEnabled());
        // On a busy computer the page can still grow, so that it cannot scroll
        // far enough yet.
        const auto isVisible = [&] {
            const QPointF centre = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
            return QRectF(QPointF(), m_window->size()).contains(centre);
        };
        for (int attempt = 0; attempt < 10; ++attempt) {
            waitUntilStill(target);
            reveal(target);
            waitUntilStill(target);
            if (isVisible()) {
                break;
            }
        }
        QVERIFY(isVisible());
        apptest::click(target);
    }
    /// Rows may still travel to their place.
    static void waitUntilStill(const QQuickItem *target)
    {
        QPointF last;
        int still = 0;
        for (int round = 0; still < 5 && round < 150; ++round) {
            const QPointF now = target->mapToScene(QPointF());
            still = now == last ? still + 1 : 0;
            last = now;
            QTest::qWait(20);
        }
    }
    void reveal(QQuickItem *target) const
    {
        for (QQuickItem *page = target; page != nullptr; page = page->parentItem()) {
            if (page->objectName().endsWith(QStringLiteral("Page"))) {
                auto *content = page->property("contentItem").value<QQuickItem *>();
                const qreal top = target->mapToItem(content, QPointF()).y();
                const qreal limit = page->property("contentHeight").toReal() - page->height();
                page->setProperty("contentY", qBound(0.0, top - (page->height() / 2), qMax(0.0, limit)));
            }
        }
    }
    void chooseInMenu(const QString &label) const
    {
        QTRY_VERIFY(apptest::findByText(m_window, label) != nullptr);
        QTest::qWait(250);
        apptest::click(apptest::findByText(m_window, label));
    }
    void type(const QString &letters) const
    {
        for (const QChar letter : letters) {
            QTest::keyClick(m_window, letter.toLatin1());
        }
    }
    [[nodiscard]] QVariantList lastArguments(const QString &method) const
    {
        const auto calls = m_services.calls(method);
        return calls.isEmpty() ? QVariantList{QStringLiteral("no call")} : calls.constLast().arguments;
    }
    void takePictures(const QString &page, const QString &name)
    {
        for (const bool narrow : {false, true}) {
            open(page, narrow ? QSize(480, 1100) : QSize(1080, 720));
            for (const bool dark : {false, true}) {
                setMode(dark ? 2 : 1);
                QTest::qWait(1200);
                const QString suffix = (narrow ? QStringLiteral("-narrow") : QString()) +
                                       (dark ? QStringLiteral("-dark") : QStringLiteral("-light"));
                QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, QStringLiteral("settings-") + name + suffix));
            }
            // The rest of a page that is taller than the window.
            auto *flickable = item(page.left(1).toLower() + page.mid(1));
            const qreal rest = flickable->property("contentHeight").toReal() - flickable->height();
            if (rest > 0) {
                flickable->setProperty("contentY", rest);
                QTest::qWait(300);
                QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR,
                                             QStringLiteral("settings-") + name +
                                                 (narrow ? QStringLiteral("-narrow-end") : QStringLiteral("-end"))));
            }
        }
    }

    MockServices &m_services;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

private Q_SLOTS:
    void init()
    {
        m_services.load(QStringLiteral("Network"), samples::networkState());
        m_services.load(QStringLiteral("Bluetooth"), samples::bluetoothState());
        m_services.load(QStringLiteral("Audio"), samples::audioState());
        m_services.load(QStringLiteral("Power"), samples::powerState());
        m_services.clearCalls();
        QVERIFY(m_services.start());
    }
    void cleanup()
    {
        m_engine.reset();
        m_window = nullptr;
        for (const char *operation :
             {"ConnectWifi", "ForgetConnection", "Pair", "Connect", "Volume", "SetVolume", "Profile", "WifiEnabled"}) {
            m_services.failWith(QString::fromLatin1(operation), {});
            m_services.release(QString::fromLatin1(operation));
        }
        m_services.stop();
    }
};

/// Runs a test on a session bus of its own.
template <typename Test>
int runPageTest(int argc, char *argv[])
{
    const apptest::TemporaryHome home;
    const PrivateBus bus;
    QGuiApplication app(argc, argv);
    nexus::ensureIconTheme();
    MockServices services(bus.address());
    Test test(services);
    return QTest::qExec(&test, argc, argv);
}
