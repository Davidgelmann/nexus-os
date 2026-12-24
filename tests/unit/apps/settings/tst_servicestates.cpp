#include "keyedlistmodel.h"
#include "pagetest.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>

using namespace Qt::StringLiterals;

/// Pages without their service or its hardware, and rows that follow a service.
class TestServiceStates : public PageTest
{
    Q_OBJECT

public:
    using PageTest::PageTest;

private Q_SLOTS:
    void modelChangesOnlyWhatDiffers();
    void missingService_data();
    void missingService();
    void missingHardware_data();
    void missingHardware();
    void serviceReturns();
};

void TestServiceStates::modelChangesOnlyWhatDiffers()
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

void TestServiceStates::missingService_data()
{
    QTest::addColumn<QString>("page");
    QTest::newRow("network") << u"NetworkPage"_s;
    QTest::newRow("bluetooth") << u"BluetoothPage"_s;
    QTest::newRow("sound") << u"SoundPage"_s;
    QTest::newRow("power") << u"PowerPage"_s;
}

void TestServiceStates::missingService()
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

void TestServiceStates::missingHardware_data()
{
    QTest::addColumn<QString>("page");
    QTest::addColumn<QString>("service");
    QTest::addColumn<QString>("title");
    QTest::newRow("network") << u"NetworkPage"_s << u"Network"_s << u"NetworkManager is not running"_s;
    QTest::newRow("bluetooth") << u"BluetoothPage"_s << u"Bluetooth"_s << u"No Bluetooth adapter found"_s;
    QTest::newRow("sound") << u"SoundPage"_s << u"Audio"_s << u"The sound server is not running"_s;
    QTest::newRow("power") << u"PowerPage"_s << u"Power"_s << u"Battery information is not available"_s;
}

void TestServiceStates::missingHardware()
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

void TestServiceStates::serviceReturns()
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

int main(int argc, char *argv[])
{
    return runPageTest<TestServiceStates>(argc, argv);
}

#include "tst_servicestates.moc"
