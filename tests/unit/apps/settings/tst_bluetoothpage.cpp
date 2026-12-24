#include "pagetest.h"

using namespace Qt::StringLiterals;

/// The Bluetooth page.
class TestBluetoothPage : public PageTest
{
    Q_OBJECT

public:
    using PageTest::PageTest;

private Q_SLOTS:
    void bluetoothShowsDevices();
    void bluetoothSearchesOnlyWhileVisible();
    void bluetoothConnectsAndRemoves();
    void bluetoothPairing_data();
    void bluetoothPairing();
    void bluetoothPairingEnds();
    void bluetoothPairFailure();
    void pictures();
};

void TestBluetoothPage::bluetoothShowsDevices()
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

void TestBluetoothPage::bluetoothSearchesOnlyWhileVisible()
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

void TestBluetoothPage::bluetoothConnectsAndRemoves()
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

void TestBluetoothPage::bluetoothPairing_data()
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

void TestBluetoothPage::bluetoothPairing()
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

void TestBluetoothPage::bluetoothPairingEnds()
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

void TestBluetoothPage::bluetoothPairFailure()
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

void TestBluetoothPage::pictures()
{
    takePictures(u"BluetoothPage"_s, u"bluetooth"_s);
}

int main(int argc, char *argv[])
{
    return runPageTest<TestBluetoothPage>(argc, argv);
}

#include "tst_bluetoothpage.moc"
