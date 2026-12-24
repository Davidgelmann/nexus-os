#include "apptest.h"
#include "keyedlistmodel.h"
#include "mockservices.h"

#include <QAbstractItemModelTester>
#include <QGuiApplication>
#include <QSignalSpy>

using namespace Qt::StringLiterals;

namespace
{

QVariantMap accessPoint(const QString &ssid, uchar strength, const QString &security, bool active, bool saved)
{
    return {{u"ssid"_s, ssid},         {u"strength"_s, QVariant::fromValue(strength)},
            {u"security"_s, security}, {u"frequency"_s, 5180U},
            {u"active"_s, active},     {u"saved"_s, saved}};
}

QVariantMap connection(const QString &uuid, const QString &name, const QString &type, bool active, bool autoconnect,
                       const QString &device)
{
    return {{u"uuid"_s, uuid},     {u"name"_s, name},     {u"type"_s, type},
            {u"active"_s, active}, {u"device"_s, device}, {u"autoconnect"_s, autoconnect}};
}

QVariantMap networkDevice(const QString &name, const QString &type, const QString &state, const QString &hardware,
                          const QStringList &addresses)
{
    return {{u"name"_s, name},
            {u"type"_s, type},
            {u"state"_s, state},
            {u"hardwareAddress"_s, hardware},
            {u"addresses"_s, addresses}};
}

Dictionaries accessPoints()
{
    return {accessPoint(u"Home 5G"_s, 92, u"wpa3"_s, true, true),
            accessPoint(u"Neighbour"_s, 71, u"wpa"_s, false, false),
            accessPoint(u"Office"_s, 64, u"wpa"_s, false, true),
            accessPoint(u"eduroam"_s, 45, u"enterprise"_s, false, false),
            accessPoint(u"Cafe on the corner"_s, 33, u"none"_s, false, false),
            accessPoint(u"Old printer"_s, 12, u"wep"_s, false, false)};
}

QVariantMap networkState()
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

QVariantMap bluetoothDevice(const QString &address, const QString &name, const QString &icon, bool paired,
                            bool connected, int battery)
{
    return {{u"address"_s, address}, {u"name"_s, name},
            {u"icon"_s, icon},       {u"paired"_s, paired},
            {u"trusted"_s, paired},  {u"connected"_s, connected},
            {u"battery"_s, battery}, {u"rssi"_s, QVariant::fromValue<short>(-60)}};
}

QVariantMap bluetoothState()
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

QVariantMap soundDevice(uint id, const QString &name, const QString &description, double volume, bool isDefault)
{
    return {{u"id"_s, id},         {u"name"_s, name},   {u"description"_s, description},
            {u"volume"_s, volume}, {u"muted"_s, false}, {u"default"_s, isDefault}};
}

QVariantMap soundStream(uint id, const QString &application, const QString &icon, const QString &title,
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

Dictionaries soundStreams()
{
    return {soundStream(71, u"Firefox"_s, u"firefox"_s, u"A long talk about the history of glass - YouTube"_s,
                        u"playback"_s, u"alsa_output.pci"_s, 0.8),
            soundStream(72, u"Calls"_s, {}, {}, u"capture"_s, u"alsa_input.pci"_s, 1.0)};
}

QVariantMap audioState()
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

QVariantMap battery(const QString &id, const QString &kind, const QString &model, double percentage,
                    const QString &state, bool system)
{
    return {{u"id"_s, id},       {u"kind"_s, kind},    {u"model"_s, model}, {u"percentage"_s, percentage},
            {u"state"_s, state}, {u"system"_s, system}};
}

QVariantMap powerState()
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

} // namespace

/// Shows each page on its own against services with the contract's types.
class TestConnectPages : public QObject
{
    Q_OBJECT

public:
    explicit TestConnectPages(MockServices &services)
        : m_services(services)
    {
    }

private:
    /// Loads one page in an application window.
    void open(const QString &page, QSize size = {1080, 720})
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
        const QString source = u"import QtQuick\nimport Nexus.AppKit\nimport Nexus.Settings\n"
                               "AppWindow { width: %1; height: %2; %3 { anchors.fill: parent } }"_s;
        m_engine->loadData(source.arg(size.width()).arg(size.height()).arg(page).toUtf8(),
                           QUrl(u"qrc:/test/Page.qml"_s));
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
        reveal(target);
        // Rows may still travel to their place.
        QTest::qWait(500);
        apptest::click(target);
    }
    void reveal(QQuickItem *target) const
    {
        for (QQuickItem *page = target; page != nullptr; page = page->parentItem()) {
            if (page->objectName().endsWith(u"Page"_s)) {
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
        return calls.isEmpty() ? QVariantList{u"no call"_s} : calls.constLast().arguments;
    }
    void takePictures(const QString &page, const QString &name)
    {
        for (const bool narrow : {false, true}) {
            open(page, narrow ? QSize(480, 1100) : QSize(1080, 720));
            for (const bool dark : {false, true}) {
                setMode(dark ? 2 : 1);
                QTest::qWait(1200);
                const QString suffix = (narrow ? u"-narrow"_s : QString()) + (dark ? u"-dark"_s : u"-light"_s);
                QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-"_s + name + suffix));
            }
            // The rest of a page that is taller than the window.
            auto *flickable = item(page.left(1).toLower() + page.mid(1));
            const qreal rest = flickable->property("contentHeight").toReal() - flickable->height();
            if (rest > 0) {
                flickable->setProperty("contentY", rest);
                QTest::qWait(300);
                QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR,
                                             u"settings-"_s + name + (narrow ? u"-narrow-end"_s : u"-end"_s)));
            }
        }
    }

    MockServices &m_services;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

private Q_SLOTS:
    void init()
    {
        m_services.load(u"Network"_s, networkState());
        m_services.load(u"Bluetooth"_s, bluetoothState());
        m_services.load(u"Audio"_s, audioState());
        m_services.load(u"Power"_s, powerState());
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

    void modelChangesOnlyWhatDiffers();
    void missingService_data();
    void missingService();
    void missingHardware_data();
    void missingHardware();
    void serviceReturns();

    void networkShowsState();
    void networkScansOnceWhenShown();
    void networkAsksForPassword();
    void networkReportsWrongPassword();
    void networkUsesSavedPassword();
    void networkRefusesEnterprise();
    void networkConnectsHidden();
    void networkForgetsAndAutoconnects();
    void networkActivatesConnections();
    void networkSwitchGoesBackAfterFailure();
    void networkSignIn();

    void bluetoothShowsDevices();
    void bluetoothSearchesOnlyWhileVisible();
    void bluetoothConnectsAndRemoves();
    void bluetoothPairing_data();
    void bluetoothPairing();
    void bluetoothPairingEnds();
    void bluetoothPairFailure();

    void soundWritesTypes();
    void soundSliderIgnoresEchoes();
    void soundAmplifiesOnlyOnRequest();
    void soundStreams();

    void powerShowsBattery();
    void powerDurations_data();
    void powerDurations();
    void powerWritesProfileAndBrightness();
    void powerWithoutProfiles();

    void pictures();
};

void TestConnectPages::modelChangesOnlyWhatDiffers()
{
    const auto row = [](const QString &id, int value) { return QVariantMap{{u"id"_s, id}, {u"value"_s, value}}; };
    KeyedListModel model;
    const QAbstractItemModelTester tester(&model);
    model.setRows({row(u"a"_s, 1), row(u"b"_s, 1), row(u"a"_s, 2)});
    model.setKey(u"id"_s);
    QCOMPARE(model.count(), 2);

    const QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
    const QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    const QSignalSpy moved(&model, &QAbstractItemModel::rowsMoved);
    const QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
    const QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
    const QVariantList wanted{row(u"b"_s, 5), row(u"c"_s, 1), row(u"a"_s, 1)};
    model.setRows(wanted);
    QCOMPARE(model.rows(), wanted);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(moved.count(), 1);
    QCOMPARE(inserted.count(), 1);
    model.setRows({row(u"c"_s, 1)});
    QCOMPARE(model.count(), 1);
    QCOMPARE(removed.count(), 2);
    QCOMPARE(reset.count(), 0);
}

void TestConnectPages::missingService_data()
{
    QTest::addColumn<QString>("page");
    QTest::newRow("network") << u"NetworkPage"_s;
    QTest::newRow("bluetooth") << u"BluetoothPage"_s;
    QTest::newRow("sound") << u"SoundPage"_s;
    QTest::newRow("power") << u"PowerPage"_s;
}

void TestConnectPages::missingService()
{
    QFETCH(const QString, page);
    m_services.stop();
    open(page);
    QVERIFY(item(u"serviceNotice"_s) == nullptr);
    QTRY_VERIFY(item(u"serviceNotice"_s) != nullptr);
    QCOMPARE(item(u"serviceNotice"_s)->property("title").toString(), u"The system service is not running"_s);
    // Nothing on the page can be used.
    for (const char *control :
         {"wifiSwitch", "networkingSwitch", "bluetoothSwitch", "outputVolume", "profileControl", "brightness"}) {
        QVERIFY2(item(QString::fromLatin1(control)) == nullptr, control);
    }
    QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-missing-"_s + page));
}

void TestConnectPages::missingHardware_data()
{
    QTest::addColumn<QString>("page");
    QTest::addColumn<QString>("service");
    QTest::addColumn<QString>("title");
    QTest::newRow("network") << u"NetworkPage"_s << u"Network"_s << u"NetworkManager is not running"_s;
    QTest::newRow("bluetooth") << u"BluetoothPage"_s << u"Bluetooth"_s << u"No Bluetooth adapter found"_s;
    QTest::newRow("sound") << u"SoundPage"_s << u"Audio"_s << u"The sound server is not running"_s;
    QTest::newRow("power") << u"PowerPage"_s << u"Power"_s << u"Battery information is not available"_s;
}

void TestConnectPages::missingHardware()
{
    QFETCH(const QString, page);
    QFETCH(const QString, service);
    QFETCH(const QString, title);
    m_services.load(service, {{u"Available"_s, false}});
    open(page);
    QTRY_VERIFY(item(u"serviceNotice"_s) != nullptr);
    QCOMPARE(item(u"serviceNotice"_s)->property("title").toString(), title);
    QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-unavailable-"_s + page));

    // No battery and no Wi-Fi adapter, although the service works.
    if (service == "Power"_L1) {
        m_services.change(service, u"Available"_s, true);
        QTRY_VERIFY(item(u"noBattery"_s) != nullptr);
        QVERIFY(item(u"batteryPercentage"_s) == nullptr);
        QVERIFY(item(u"brightness"_s) == nullptr);
    } else if (service == "Network"_L1) {
        m_services.change(service, u"Available"_s, true);
        QTRY_VERIFY(item(u"noWifi"_s) != nullptr);
        QVERIFY(item(u"wifiSwitch"_s) == nullptr);
    } else if (service == "Audio"_L1) {
        m_services.change(service, u"Available"_s, true);
        QTRY_VERIFY(item(u"noOutput"_s) != nullptr);
        QVERIFY(item(u"noInput"_s) != nullptr);
        QVERIFY(item(u"noStreams"_s) != nullptr);
        QVERIFY(item(u"outputVolume"_s) == nullptr);
    }
}

void TestConnectPages::serviceReturns()
{
    open(u"SoundPage"_s);
    QTRY_VERIFY(item(u"outputVolume"_s) != nullptr);
    m_services.stop();
    QTRY_VERIFY(item(u"serviceNotice"_s) != nullptr);
    QVERIFY(item(u"outputVolume"_s) == nullptr);
    m_services.start();
    QTRY_VERIFY(item(u"outputVolume"_s) != nullptr);
    QVERIFY(item(u"serviceNotice"_s) == nullptr);
}

void TestConnectPages::networkShowsState()
{
    open(u"NetworkPage"_s);
    QTRY_COMPARE(text(u"networkSummary"_s), u"Connected to Home 5G"_s);
    QCOMPARE(item(u"networkSummary"_s)->property("subtitle").toString(), u"The internet can be reached."_s);
    QCOMPARE(item(u"network:Home 5G"_s)->property("subtitle").toString(), u"Connected"_s);
    QCOMPARE(item(u"network:Office"_s)->property("subtitle").toString(), u"Saved"_s);
    QCOMPARE(item(u"network:Neighbour"_s)->property("subtitle").toString(), u"Secured"_s);
    QCOMPARE(item(u"network:Home 5G"_s)->property("symbol").toString(),
             u"network-wireless-signal-excellent-symbolic"_s);
    QCOMPARE(item(u"network:Old printer"_s)->property("symbol").toString(), u"network-wireless-signal-weak-symbolic"_s);
    QVERIFY(inside(u"network:Neighbour"_s, u"lock"_s) != nullptr);
    QVERIFY(inside(u"network:Cafe on the corner"_s, u"lock"_s) == nullptr);
    // Only the saved network that is not in range is listed again.
    QVERIFY(inside(u"savedCard"_s, u"connection:Hotel Miramar"_s) != nullptr);
    QVERIFY(inside(u"savedCard"_s, u"connection:Office"_s) == nullptr);
    QVERIFY(item(u"device:lo"_s) == nullptr);

    press(inside(u"device:wlp2s0"_s, u"deviceHeader"_s));
    QTRY_VERIFY(inside(u"device:wlp2s0"_s, u"deviceAddresses"_s) != nullptr);
    QCOMPARE(inside(u"device:wlp2s0"_s, u"deviceAddresses"_s)->property("text").toString(),
             u"192.168.178.42/24\nfe80::9c1b:52ff:fe4a:77d0/64"_s);

    // A new strength keeps the row.
    const QQuickItem *row = item(u"network:Neighbour"_s);
    Dictionaries changed = accessPoints();
    changed[1][u"strength"_s] = QVariant::fromValue<uchar>(99);
    changed.move(1, 0);
    m_services.change(u"Network"_s, u"AccessPoints"_s, QVariant::fromValue(changed));
    QTRY_COMPARE(row->property("symbol").toString(), u"network-wireless-signal-excellent-symbolic"_s);
    QCOMPARE(item(u"network:Neighbour"_s), row);
}

void TestConnectPages::networkScansOnceWhenShown()
{
    open(u"NetworkPage"_s);
    QTRY_COMPARE(m_services.calls(u"ScanWifi"_s).size(), 1);
    // New results must not start the next scan.
    m_services.change(u"Network"_s, u"AccessPoints"_s, QVariant::fromValue(accessPoints().mid(1)));
    QTest::qWait(1500);
    QCOMPARE(m_services.calls(u"ScanWifi"_s).size(), 1);
    QTRY_VERIFY(item(u"scanButton"_s)->isEnabled());
    press(item(u"scanButton"_s));
    QTRY_COMPARE(m_services.calls(u"ScanWifi"_s).size(), 2);

    // No scan while Wi-Fi is off.
    m_services.change(u"Network"_s, u"WifiEnabled"_s, false);
    QTRY_VERIFY(item(u"wifiCard"_s) == nullptr);
    QTest::qWait(500);
    QCOMPARE(m_services.calls(u"ScanWifi"_s).size(), 2);
}

void TestConnectPages::networkAsksForPassword()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"network:Neighbour"_s) != nullptr);
    press(item(u"network:Neighbour"_s));
    QTRY_VERIFY(item(u"password"_s) != nullptr);
    QQuickItem *password = item(u"password"_s);
    QTRY_VERIFY(password->hasActiveFocus());
    QQuickItem *confirm = inside(u"wifiDialog"_s, u"dialogConfirm"_s);
    QVERIFY(!confirm->isEnabled());
    type(u"1234567"_s);
    QVERIFY(!confirm->isEnabled());
    type(u"8"_s);
    QVERIFY(confirm->isEnabled());
    password->setProperty("text", QString(63, u'x'));
    QVERIFY(confirm->isEnabled());
    password->setProperty("text", QString(64, u'x'));
    QVERIFY(!confirm->isEnabled());
    password->setProperty("text", QString(64, u'a'));
    QVERIFY(confirm->isEnabled());

    constexpr int hidden = 2; // TextInput.Password
    QCOMPARE(password->property("echoMode").toInt(), hidden);
    apptest::click(item(u"revealPassword"_s));
    QCOMPARE(password->property("echoMode").toInt(), 0);

    password->setProperty("text", u"correct horse"_s);
    password->forceActiveFocus();
    m_services.hold(u"ConnectWifi"_s);
    QTest::keyClick(m_window, Qt::Key_Return);
    QTRY_COMPARE(m_services.calls(u"ConnectWifi"_s).size(), 1);
    QCOMPARE(lastArguments(u"ConnectWifi"_s), QVariantList({u"Neighbour"_s, u"correct horse"_s, false}));
    QCOMPARE(m_services.calls(u"ConnectWifi"_s).constFirst().signature, u"ssb"_s);
    QVERIFY(!confirm->isEnabled());
    m_services.release(u"ConnectWifi"_s);
    QTRY_VERIFY(item(u"wifiDialog"_s) == nullptr);
    QVERIFY(item(u"networkError"_s) == nullptr);
    QVERIFY2(password->property("text").toString().isEmpty(), "the password must not stay in memory");
}

void TestConnectPages::networkReportsWrongPassword()
{
    m_services.failWith(u"ConnectWifi"_s, u"Failed"_s, u"secrets were required"_s);
    open(u"NetworkPage"_s, {480, 720});
    QTRY_VERIFY(item(u"network:Neighbour"_s) != nullptr);
    press(item(u"network:Neighbour"_s));
    QTRY_VERIFY(item(u"password"_s) != nullptr && item(u"password"_s)->hasActiveFocus());
    type(u"wrong password"_s);
    QTest::keyClick(m_window, Qt::Key_Return);
    QTRY_COMPARE(text(u"wifiProblem"_s), u"Could not connect to Neighbour. Check the password and try again."_s);
    QVERIFY(item(u"password"_s)->property("invalid").toBool());
    QTest::qWait(300);
    QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-wrong-password"_s));
    QTest::keyClick(m_window, Qt::Key_Escape);
    QTRY_VERIFY(item(u"wifiDialog"_s) == nullptr);
}

void TestConnectPages::networkUsesSavedPassword()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"network:Office"_s) != nullptr);
    press(item(u"network:Office"_s));
    QTRY_COMPARE(lastArguments(u"ConnectWifi"_s), QVariantList({u"Office"_s, QString(), false}));
    QVERIFY(item(u"wifiDialog"_s) == nullptr);

    // A saved password that no longer works is asked for again.
    m_services.failWith(u"ConnectWifi"_s, u"Failed"_s);
    press(item(u"network:Office"_s));
    QTRY_VERIFY(item(u"wifiDialog"_s) != nullptr);
    QVERIFY(text(u"wifiProblem"_s).contains(u"saved password may be wrong"_s));
    QTest::keyClick(m_window, Qt::Key_Escape);
    QTRY_VERIFY(item(u"wifiDialog"_s) == nullptr);

    // An open network needs none, and its failure is shown on the page.
    m_services.failWith(u"ConnectWifi"_s, u"NotAvailable"_s);
    press(item(u"network:Cafe on the corner"_s));
    QTRY_VERIFY(item(u"networkError"_s) != nullptr);
    QVERIFY(text(u"networkError"_s).startsWith(u"Could not connect to Cafe on the corner."_s));
}

void TestConnectPages::networkRefusesEnterprise()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"network:eduroam"_s) != nullptr);
    QCOMPARE(item(u"network:eduroam"_s)->property("subtitle").toString(),
             u"Networks with a user name are not supported yet"_s);
    press(item(u"network:eduroam"_s));
    QTest::qWait(300);
    QVERIFY(item(u"wifiDialog"_s) == nullptr);
    QVERIFY(m_services.calls(u"ConnectWifi"_s).isEmpty());
}

void TestConnectPages::networkConnectsHidden()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"hiddenNetwork"_s) != nullptr);
    press(item(u"hiddenNetwork"_s));
    QTRY_VERIFY(item(u"networkName"_s) != nullptr && item(u"networkName"_s)->hasActiveFocus());
    QQuickItem *confirm = inside(u"wifiDialog"_s, u"dialogConfirm"_s);
    QVERIFY(!confirm->isEnabled());
    type(u"Attic"_s);
    // Without a password the network is an open one.
    QVERIFY(confirm->isEnabled());
    QTest::keyClick(m_window, Qt::Key_Return);
    type(u"short"_s);
    QVERIFY(!confirm->isEnabled());
    type(u"er secret"_s);
    QTest::qWait(300);
    QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-hidden-network"_s));
    apptest::click(confirm);
    QTRY_COMPARE(lastArguments(u"ConnectWifi"_s), QVariantList({u"Attic"_s, u"shorter secret"_s, true}));
    QTRY_VERIFY(item(u"wifiDialog"_s) == nullptr);
}

void TestConnectPages::networkForgetsAndAutoconnects()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"network:Office"_s) != nullptr);
    press(inside(u"network:Office"_s, u"networkMenu"_s));
    QTRY_VERIFY(item(u"connectionMenu"_s) != nullptr);
    QTest::qWait(300);
    QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-network-menu"_s));
    chooseInMenu(u"Connect automatically"_s);
    QTRY_COMPARE(lastArguments(u"SetAutoconnect"_s), QVariantList({u"u-office"_s, false}));

    m_services.failWith(u"ForgetConnection"_s, u"NotAuthorized"_s);
    press(inside(u"network:Office"_s, u"networkMenu"_s));
    chooseInMenu(u"Forget…"_s);
    QTRY_VERIFY(item(u"forgetDialog"_s) != nullptr);
    QVERIFY(m_services.calls(u"ForgetConnection"_s).isEmpty());
    QTest::qWait(300);
    apptest::click(inside(u"forgetDialog"_s, u"dialogConfirm"_s));
    QTRY_COMPARE(lastArguments(u"ForgetConnection"_s), QVariantList({u"u-office"_s}));
    QTRY_COMPARE(text(u"networkError"_s), u"Office was not deleted. You do not have permission to do this."_s);
}

void TestConnectPages::networkActivatesConnections()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"connection:Wired connection 1"_s) != nullptr);
    press(inside(u"connection:Wired connection 1"_s, u"activate"_s));
    QTRY_COMPARE(lastArguments(u"ActivateConnection"_s), QVariantList({u"u-wired"_s}));
    press(inside(u"connection:Company VPN"_s, u"activate"_s));
    QTRY_COMPARE(lastArguments(u"DeactivateConnection"_s), QVariantList({u"u-vpn"_s}));
}

void TestConnectPages::networkSwitchGoesBackAfterFailure()
{
    m_services.failWith(u"WifiEnabled"_s, u"NotAuthorized"_s);
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"wifiSwitch"_s) != nullptr);
    QVERIFY(item(u"wifiSwitch"_s)->property("checked").toBool());
    press(item(u"wifiSwitch"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"WifiEnabled"_s, false}));
    QTRY_VERIFY(item(u"networkError"_s) != nullptr);
    QVERIFY(item(u"wifiSwitch"_s)->property("checked").toBool());

    m_services.failWith(u"WifiEnabled"_s, {});
    press(item(u"wifiSwitch"_s));
    QTRY_VERIFY(item(u"wifiCard"_s) == nullptr);
    QVERIFY(!item(u"wifiSwitch"_s)->property("checked").toBool());
}

void TestConnectPages::networkSignIn()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"networkSummary"_s) != nullptr);
    QVERIFY(item(u"signIn"_s) == nullptr);
    m_services.change(u"Network"_s, u"Connectivity"_s, u"portal"_s);
    QTRY_VERIFY(item(u"signIn"_s) != nullptr);
}

void TestConnectPages::bluetoothShowsDevices()
{
    open(u"BluetoothPage"_s);
    QTRY_VERIFY(item(u"device:AA:00:00:00:00:01"_s) != nullptr);
    QCOMPARE(item(u"device:AA:00:00:00:00:01"_s)->property("subtitle").toString(), u"Connected, battery 80 %"_s);
    QCOMPARE(item(u"device:AA:00:00:00:00:02"_s)->property("subtitle").toString(), u"Not connected"_s);
    // Devices with a name come first, in alphabetical order.
    const qreal keyboard = item(u"device:BB:00:00:00:00:05"_s)->mapToScene({}).y();
    const qreal phone = item(u"device:BB:00:00:00:00:04"_s)->mapToScene({}).y();
    const qreal nameless = item(u"device:BB:00:00:00:00:03"_s)->mapToScene({}).y();
    QVERIFY(keyboard < phone && phone < nameless);
    QCOMPARE(text(u"device:BB:00:00:00:00:03"_s), u"BB:00:00:00:00:03"_s);

    press(item(u"discoverableSwitch"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Discoverable"_s, true}));
    press(item(u"bluetoothSwitch"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Enabled"_s, false}));
    QTRY_VERIFY(item(u"foundCard"_s) == nullptr);
}

void TestConnectPages::bluetoothSearchesOnlyWhileVisible()
{
    open(u"BluetoothPage"_s);
    QTRY_COMPARE(m_services.calls(u"StartDiscovery"_s).size(), 1);
    QVERIFY(m_services.calls(u"StopDiscovery"_s).isEmpty());
    QQuickItem *page = item(u"bluetoothPage"_s);
    page->setVisible(false);
    QTRY_COMPARE(m_services.calls(u"StopDiscovery"_s).size(), 1);
    page->setVisible(true);
    QTRY_COMPARE(m_services.calls(u"StartDiscovery"_s).size(), 2);

    // The service ended the search by itself.
    m_services.change(u"Bluetooth"_s, u"Discovering"_s, false);
    QTRY_VERIFY(item(u"searchAgain"_s)->isEnabled());
    press(item(u"searchAgain"_s));
    QTRY_COMPARE(m_services.calls(u"StartDiscovery"_s).size(), 3);
}

void TestConnectPages::bluetoothConnectsAndRemoves()
{
    m_services.failWith(u"Connect"_s, u"Failed"_s, u"br-connection-page-timeout"_s);
    open(u"BluetoothPage"_s);
    QTRY_VERIFY(item(u"device:AA:00:00:00:00:02"_s) != nullptr);
    press(inside(u"device:AA:00:00:00:00:02"_s, u"connectDevice"_s));
    QTRY_COMPARE(lastArguments(u"Connect"_s), QVariantList({u"AA:00:00:00:00:02"_s}));
    QTRY_VERIFY(text(u"bluetoothError"_s).startsWith(u"Could not connect MX Master 3S."_s));
    press(inside(u"device:AA:00:00:00:00:01"_s, u"connectDevice"_s));
    QTRY_COMPARE(lastArguments(u"Disconnect"_s), QVariantList({u"AA:00:00:00:00:01"_s}));

    QTRY_VERIFY(inside(u"device:AA:00:00:00:00:01"_s, u"removeDevice"_s)->isEnabled());
    press(inside(u"device:AA:00:00:00:00:01"_s, u"removeDevice"_s));
    QTRY_VERIFY(item(u"removeDialog"_s) != nullptr);
    QVERIFY(m_services.calls(u"Remove"_s).isEmpty());
    QTest::qWait(300);
    apptest::click(inside(u"removeDialog"_s, u"dialogConfirm"_s));
    QTRY_COMPARE(lastArguments(u"Remove"_s), QVariantList({u"AA:00:00:00:00:01"_s}));
}

void TestConnectPages::bluetoothPairing_data()
{
    QTest::addColumn<QString>("kind");
    QTest::addColumn<QString>("code");
    QTest::addColumn<QString>("typed");
    QTest::addColumn<bool>("accept");
    QTest::newRow("confirm") << u"confirm"_s << u"048213"_s << QString() << true;
    QTest::newRow("confirm, refused") << u"confirm"_s << u"048213"_s << QString() << false;
    QTest::newRow("show") << u"show"_s << u"731902"_s << QString() << true;
    QTest::newRow("enter-pin") << u"enter-pin"_s << QString() << u"0000"_s << true;
    QTest::newRow("enter-passkey") << u"enter-passkey"_s << QString() << u"482911"_s << true;
    QTest::newRow("authorize") << u"authorize"_s << QString() << QString() << true;
}

void TestConnectPages::bluetoothPairing()
{
    QFETCH(const QString, kind);
    QFETCH(const QString, code);
    QFETCH(const QString, typed);
    QFETCH(const bool, accept);
    const QString address = u"BB:00:00:00:00:05"_s;
    m_services.hold(u"Pair"_s);
    open(u"BluetoothPage"_s, {480, 720});
    QTRY_VERIFY(item(u"device:"_s + address) != nullptr);
    press(item(u"device:"_s + address));
    QTRY_COMPARE(lastArguments(u"Pair"_s), QVariantList({address}));
    QTRY_COMPARE(item(u"device:"_s + address)->property("subtitle").toString(), u"Pairing…"_s);

    m_services.emitSignal(u"Bluetooth"_s, u"PairingRequested"_s, {address, kind, code});
    QTRY_VERIFY(item(u"pairingDialog"_s) != nullptr);
    QVERIFY(item(u"pairingDialog"_s)->property("title").toString().contains(u"Keychron K3"_s));
    QCOMPARE(text(u"pairingCode"_s), code);
    QQuickItem *confirm = inside(u"pairingDialog"_s, u"dialogConfirm"_s);
    QTest::qWait(300);
    if (!typed.isEmpty()) {
        QVERIFY(!confirm->isEnabled());
        QVERIFY(item(u"pairingField"_s)->hasActiveFocus());
        type(typed);
    }
    if (accept) {
        QVERIFY(apptest::savePicture(m_window, SCREENSHOT_DIR, u"settings-pairing-"_s + kind));
        apptest::click(confirm);
    } else {
        QTest::keyClick(m_window, Qt::Key_Escape);
    }
    if (kind == "show"_L1) {
        QTRY_COMPARE(lastArguments(u"CancelPairing"_s), QVariantList({address}));
        QVERIFY(m_services.calls(u"AnswerPairing"_s).isEmpty());
    } else {
        QTRY_COMPARE(lastArguments(u"AnswerPairing"_s), QVariantList({address, accept, typed}));
        QCOMPARE(m_services.calls(u"AnswerPairing"_s).constLast().signature, u"sbs"_s);
    }
    QTRY_VERIFY(item(u"pairingDialog"_s) == nullptr);
}

void TestConnectPages::bluetoothPairingEnds()
{
    open(u"BluetoothPage"_s);
    QTRY_VERIFY(item(u"foundCard"_s) != nullptr);
    const QString first = u"BB:00:00:00:00:05"_s;
    const QString second = u"BB:00:00:00:00:04"_s;
    m_services.emitSignal(u"Bluetooth"_s, u"PairingRequested"_s, {first, u"show"_s, u"111111"_s});
    m_services.emitSignal(u"Bluetooth"_s, u"PairingRequested"_s, {second, u"confirm"_s, u"222222"_s});
    QTRY_COMPARE(text(u"pairingCode"_s), u"111111"_s);
    m_services.emitSignal(u"Bluetooth"_s, u"PairingEnded"_s, {first});
    QTRY_COMPARE(text(u"pairingCode"_s), u"222222"_s);
    m_services.emitSignal(u"Bluetooth"_s, u"PairingEnded"_s, {second});
    QTRY_VERIFY(item(u"pairingDialog"_s) == nullptr);
    QVERIFY(m_services.calls(u"AnswerPairing"_s).isEmpty());
    QVERIFY(m_services.calls(u"CancelPairing"_s).isEmpty());
}

void TestConnectPages::bluetoothPairFailure()
{
    m_services.failWith(u"Pair"_s, u"Cancelled"_s);
    open(u"BluetoothPage"_s);
    QTRY_VERIFY(item(u"device:BB:00:00:00:00:04"_s) != nullptr);
    press(item(u"device:BB:00:00:00:00:04"_s));
    QTRY_COMPARE(m_services.calls(u"Pair"_s).size(), 1);
    QTest::qWait(300);
    QVERIFY2(item(u"bluetoothError"_s) == nullptr, "cancelling is not an error");
    m_services.failWith(u"Pair"_s, u"Busy"_s);
    press(item(u"device:BB:00:00:00:00:04"_s));
    QTRY_VERIFY(text(u"bluetoothError"_s).startsWith(u"Could not pair with Pixel 9."_s));
}

void TestConnectPages::soundWritesTypes()
{
    open(u"SoundPage"_s);
    QTRY_COMPARE(text(u"outputDevice"_s), u"Built-in speakers"_s);
    QCOMPARE(text(u"inputDevice"_s), u"Built-in microphone"_s);
    press(item(u"outputDevice"_s));
    chooseInMenu(u"WH-1000XM5"_s);
    QTRY_COMPARE(lastArguments(u"SetDefault"_s), QVariantList({u"output"_s, u"bluez_output.aa"_s}));

    press(inside(u"outputVolume"_s, u"mute"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Muted"_s, true}));
    QTRY_COMPARE(inside(u"outputVolume"_s, u"volumeText"_s)->property("text").toString(), u"Muted"_s);
    press(inside(u"inputVolume"_s, u"mute"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"InputMuted"_s, true}));

    // Whole numbers must still be sent as doubles.
    QQuickItem *slider = inside(u"inputVolume"_s, u"volume"_s);
    slider->forceActiveFocus(Qt::TabFocusReason);
    for (int i = 0; i < 8; ++i) {
        QTest::keyClick(m_window, Qt::Key_Right);
    }
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"InputVolume"_s, 1.0}));
    QCOMPARE(m_services.calls(u"Set"_s).constLast().signature, u"double"_s);
    QVERIFY(item(u"soundError"_s) == nullptr);
}

void TestConnectPages::soundSliderIgnoresEchoes()
{
    open(u"SoundPage"_s);
    QTRY_VERIFY(item(u"outputVolume"_s) != nullptr);
    QTest::qWait(500);
    QQuickItem *slider = inside(u"outputVolume"_s, u"volume"_s);
    QCOMPARE(slider->property("value").toDouble(), 0.45);
    // Showing the page and values from the service write nothing.
    m_services.change(u"Audio"_s, u"Volume"_s, 0.2);
    QTRY_COMPARE(slider->property("value").toDouble(), 0.2);
    QTest::qWait(200);
    QVERIFY(m_services.calls(u"Set"_s).isEmpty());

    const auto at = [&](double part) {
        return slider->mapToScene(QPointF(10 + ((slider->width() - 20) * part), slider->height() / 2)).toPoint();
    };
    QTest::mousePress(m_window, Qt::LeftButton, {}, at(0.2));
    for (int step = 1; step <= 40; ++step) {
        QTest::mouseMove(m_window, at(0.2 + (step * 0.01)));
        QTest::qWait(5);
        const double here = slider->property("value").toDouble();
        // A late report of an earlier position.
        m_services.change(u"Audio"_s, u"Volume"_s, 0.25);
        QTest::qWait(5);
        QCOMPARE(slider->property("value").toDouble(), here);
    }
    const auto during = m_services.calls(u"Set"_s).size();
    QVERIFY2(during > 1 && during < 25, qPrintable(QString::number(during)));
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, at(0.6));
    const double released = slider->property("value").toDouble();
    QVERIFY(qAbs(released - 0.6) < 0.02);
    QTRY_COMPARE(lastArguments(u"Set"_s).value(1).toDouble(), released);
    // The final value is confirmed and stays.
    QTest::qWait(1000);
    QCOMPARE(slider->property("value").toDouble(), released);

    m_services.failWith(u"Volume"_s, u"Failed"_s, u"no such node"_s);
    slider->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_window, Qt::Key_Left);
    QTRY_VERIFY(item(u"soundError"_s) != nullptr);
    QCOMPARE(slider->property("value").toDouble(), released);
}

void TestConnectPages::soundAmplifiesOnlyOnRequest()
{
    open(u"SoundPage"_s);
    QTRY_VERIFY(item(u"outputVolume"_s) != nullptr);
    QQuickItem *slider = inside(u"outputVolume"_s, u"volume"_s);
    QCOMPARE(slider->property("to").toDouble(), 1.0);
    press(item(u"amplifySwitch"_s));
    QTRY_COMPARE(slider->property("to").toDouble(), 1.5);
    QVERIFY(m_services.calls(u"Set"_s).isEmpty());
    slider->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_window, Qt::Key_End);
    for (int i = 0; i < 30; ++i) {
        QTest::keyClick(m_window, Qt::Key_Right);
    }
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Volume"_s, 1.5}));
    QTest::qWait(900);
    press(item(u"amplifySwitch"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Volume"_s, 1.0}));
    QTRY_COMPARE(slider->property("to").toDouble(), 1.0);
    // Already loud when the page opens.
    m_services.change(u"Audio"_s, u"Volume"_s, 1.3);
    QTRY_COMPARE(slider->property("to").toDouble(), 1.5);
    QTRY_COMPARE(slider->property("value").toDouble(), 1.3);
    QVERIFY(item(u"amplifySwitch"_s)->property("checked").toBool());
}

void TestConnectPages::soundStreams()
{
    open(u"SoundPage"_s);
    QTRY_VERIFY(item(u"stream:71"_s) != nullptr);
    // Only one input, so there is nothing to choose for the recording.
    QVERIFY(inside(u"stream:72"_s, u"streamDevice"_s) == nullptr);
    press(inside(u"stream:71"_s, u"streamDevice"_s));
    chooseInMenu(u"WH-1000XM5"_s);
    QTRY_COMPARE(lastArguments(u"MoveStream"_s), QVariantList({u"playback"_s, 71U, u"bluez_output.aa"_s}));
    QCOMPARE(m_services.calls(u"MoveStream"_s).constLast().signature, u"sus"_s);
    press(inside(u"stream:72"_s, u"mute"_s));
    QTRY_COMPARE(lastArguments(u"SetMuted"_s), QVariantList({u"capture"_s, 72U, true}));

    QQuickItem *slider = inside(u"stream:71"_s, u"volume"_s);
    slider->forceActiveFocus(Qt::TabFocusReason);
    for (int i = 0; i < 6; ++i) {
        QTest::keyClick(m_window, Qt::Key_Right);
    }
    QTRY_COMPARE(lastArguments(u"SetVolume"_s), QVariantList({u"playback"_s, 71U, 1.0}));
    QCOMPARE(m_services.calls(u"SetVolume"_s).constLast().signature, u"sud"_s);
    QVERIFY(item(u"soundError"_s) == nullptr);
    m_services.failWith(u"SetVolume"_s, u"NotFound"_s);
    QTest::keyClick(m_window, Qt::Key_Left);
    QTRY_VERIFY(text(u"soundError"_s).startsWith(u"The volume was not changed."_s));

    m_services.change(u"Audio"_s, u"Streams"_s, QVariant::fromValue(Dictionaries{}));
    QTRY_VERIFY(item(u"noStreams"_s) != nullptr);
}

void TestConnectPages::powerShowsBattery()
{
    open(u"PowerPage"_s);
    QTRY_COMPARE(text(u"batteryPercentage"_s), u"63 %"_s);
    QCOMPARE(text(u"batteryState"_s), u"On battery, 3 hours and 20 minutes left"_s);
    QVERIFY(item(u"batteryLow"_s) == nullptr);
    // The only battery of the computer is shown above, not in the list.
    QVERIFY(item(u"battery:BAT0"_s) == nullptr);
    QCOMPARE(text(u"battery:mouse"_s), u"MX Master 3S"_s);
    QCOMPARE(text(u"battery:headset"_s), u"Headset"_s);

    m_services.change(u"Power"_s, u"Percentage"_s, 7.0);
    QTRY_VERIFY(item(u"batteryLow"_s) != nullptr);
    m_services.change(u"Power"_s, u"State"_s, u"charging"_s);
    m_services.change(u"Power"_s, u"SecondsToFull"_s, qlonglong(3600));
    QTRY_COMPARE(text(u"batteryState"_s), u"Charging, full in 1 hour"_s);
    QVERIFY(item(u"batteryLow"_s) == nullptr);
    m_services.change(u"Power"_s, u"State"_s, u"full"_s);
    QTRY_COMPARE(text(u"batteryState"_s), u"Fully charged"_s);
}

void TestConnectPages::powerDurations_data()
{
    QTest::addColumn<qlonglong>("seconds");
    QTest::addColumn<QString>("words");
    QTest::newRow("unknown") << 0LL << u"On battery"_s;
    QTest::newRow("seconds") << 20LL << u"On battery, less than a minute left"_s;
    QTest::newRow("one minute") << 60LL << u"On battery, 1 minute left"_s;
    QTest::newRow("almost an hour") << 3590LL << u"On battery, 1 hour left"_s;
    QTest::newRow("both") << 3660LL << u"On battery, 1 hour and 1 minute left"_s;
}

void TestConnectPages::powerDurations()
{
    QFETCH(const qlonglong, seconds);
    QFETCH(const QString, words);
    QVariantMap state = powerState();
    state[u"SecondsToEmpty"_s] = seconds;
    m_services.load(u"Power"_s, state);
    open(u"PowerPage"_s);
    QTRY_COMPARE(text(u"batteryState"_s), words);
}

void TestConnectPages::powerWritesProfileAndBrightness()
{
    open(u"PowerPage"_s);
    QTRY_VERIFY(item(u"profileControl"_s) != nullptr);
    QCOMPARE(item(u"profileControl"_s)->property("currentValue").toInt(), 1);
    press(apptest::findByText(m_window, u"Performance"_s));
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Profile"_s, u"performance"_s}));
    QTRY_COMPARE(item(u"profileControl"_s)->property("currentValue").toInt(), 2);
    QVERIFY(text(u"profileText"_s).startsWith(u"Fastest."_s));

    m_services.failWith(u"Profile"_s, u"NotAuthorized"_s);
    press(apptest::findByText(m_window, u"Balanced"_s));
    QTRY_VERIFY(item(u"powerError"_s) != nullptr);
    QCOMPARE(item(u"profileControl"_s)->property("currentValue").toInt(), 2);

    QQuickItem *slider = item(u"brightness"_s);
    slider->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_window, Qt::Key_Home);
    for (int i = 0; i < 20; ++i) {
        QTest::keyClick(m_window, Qt::Key_Right);
    }
    QTRY_COMPARE(lastArguments(u"Set"_s), QVariantList({u"Brightness"_s, 1.0}));
}

void TestConnectPages::powerWithoutProfiles()
{
    QVariantMap state = powerState();
    state[u"Profile"_s] = QString();
    state[u"Profiles"_s] = QStringList();
    state[u"HasBacklight"_s] = false;
    m_services.load(u"Power"_s, state);
    open(u"PowerPage"_s);
    QTRY_VERIFY(text(u"profileText"_s).startsWith(u"Power profiles are not available."_s));
    QVERIFY(item(u"profileControl"_s) == nullptr);
    QVERIFY(item(u"brightness"_s) == nullptr);
}

void TestConnectPages::pictures()
{
    takePictures(u"NetworkPage"_s, u"network"_s);
    takePictures(u"BluetoothPage"_s, u"bluetooth"_s);
    takePictures(u"SoundPage"_s, u"sound"_s);
    takePictures(u"PowerPage"_s, u"power"_s);
}

int main(int argc, char *argv[])
{
    const apptest::TemporaryHome home;
    const PrivateBus bus;
    QGuiApplication app(argc, argv);
    nexus::ensureIconTheme();
    MockServices services(bus.address());
    TestConnectPages test(services);
    return QTest::qExec(&test, argc, argv);
}

#include "tst_connectpages.moc"
