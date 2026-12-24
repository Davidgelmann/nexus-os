#include "pagetest.h"

using namespace Qt::StringLiterals;

/// The network page.
class TestNetworkPage : public PageTest
{
    Q_OBJECT

public:
    using PageTest::PageTest;

private Q_SLOTS:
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
    void pictures();
};

void TestNetworkPage::networkShowsState()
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
    Dictionaries changed = samples::accessPoints();
    changed[1][u"strength"_s] = QVariant::fromValue<uchar>(99);
    changed.move(1, 0);
    m_services.change(u"Network"_s, u"AccessPoints"_s, QVariant::fromValue(changed));
    QTRY_COMPARE(row->property("symbol").toString(), u"network-wireless-signal-excellent-symbolic"_s);
    QCOMPARE(item(u"network:Neighbour"_s), row);
}

void TestNetworkPage::networkScansOnceWhenShown()
{
    open(u"NetworkPage"_s);
    QTRY_COMPARE(m_services.calls(u"ScanWifi"_s).size(), 1);
    // New results must not start the next scan.
    m_services.change(u"Network"_s, u"AccessPoints"_s, QVariant::fromValue(samples::accessPoints().mid(1)));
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

void TestNetworkPage::networkAsksForPassword()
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

    // Nor can the next person bring it back.
    press(item(u"network:Neighbour"_s));
    QTRY_VERIFY(item(u"password"_s) != nullptr && item(u"password"_s)->hasActiveFocus());
    apptest::click(item(u"revealPassword"_s));
    password->forceActiveFocus();
    QTest::keyClick(m_window, Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(password->property("text").toString().isEmpty());
    QVERIFY(!password->property("canUndo").toBool());
    QTest::keyClick(m_window, Qt::Key_Escape);
    QTRY_VERIFY(item(u"wifiDialog"_s) == nullptr);
}

void TestNetworkPage::networkReportsWrongPassword()
{
    m_services.failWith(u"ConnectWifi"_s, u"InvalidArgument"_s, u"secrets were required"_s);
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

    // Another failure does not blame the password, but it can be tried again.
    m_services.failWith(u"ConnectWifi"_s, u"Failed"_s, u"no address"_s);
    QTest::keyClick(m_window, Qt::Key_Return);
    QTRY_COMPARE(text(u"wifiProblem"_s), u"Could not connect to Neighbour. Details: no address"_s);
    QVERIFY(inside(u"wifiDialog"_s, u"dialogConfirm"_s)->isEnabled());
    QTest::keyClick(m_window, Qt::Key_Escape);
    QTRY_VERIFY(item(u"wifiDialog"_s) == nullptr);
}

void TestNetworkPage::networkUsesSavedPassword()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"network:Office"_s) != nullptr);
    press(item(u"network:Office"_s));
    QTRY_COMPARE(lastArguments(u"ConnectWifi"_s), QVariantList({u"Office"_s, QString(), false}));
    QVERIFY(item(u"wifiDialog"_s) == nullptr);

    // A saved password that no longer works is asked for again.
    m_services.failWith(u"ConnectWifi"_s, u"InvalidArgument"_s);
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

void TestNetworkPage::networkRefusesEnterprise()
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

void TestNetworkPage::networkConnectsHidden()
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

void TestNetworkPage::networkForgetsAndAutoconnects()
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

void TestNetworkPage::networkActivatesConnections()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"connection:Wired connection 1"_s) != nullptr);
    press(inside(u"connection:Wired connection 1"_s, u"activate"_s));
    QTRY_COMPARE(lastArguments(u"ActivateConnection"_s), QVariantList({u"u-wired"_s}));
    press(inside(u"connection:Company VPN"_s, u"activate"_s));
    QTRY_COMPARE(lastArguments(u"DeactivateConnection"_s), QVariantList({u"u-vpn"_s}));
}

void TestNetworkPage::networkSwitchGoesBackAfterFailure()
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

void TestNetworkPage::networkSignIn()
{
    open(u"NetworkPage"_s);
    QTRY_VERIFY(item(u"networkSummary"_s) != nullptr);
    QVERIFY(item(u"signIn"_s) == nullptr);
    m_services.change(u"Network"_s, u"Connectivity"_s, u"portal"_s);
    QTRY_VERIFY(item(u"signIn"_s) != nullptr);
}

void TestNetworkPage::pictures()
{
    takePictures(u"NetworkPage"_s, u"network"_s);
}

int main(int argc, char *argv[])
{
    return runPageTest<TestNetworkPage>(argc, argv);
}

#include "tst_networkpage.moc"
