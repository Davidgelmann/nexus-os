#include "pagetest.h"

using namespace Qt::StringLiterals;

/// The power page.
class TestPowerPage : public PageTest
{
    Q_OBJECT

public:
    using PageTest::PageTest;

private Q_SLOTS:
    void powerShowsBattery();
    void powerDurations_data();
    void powerDurations();
    void powerWritesProfileAndBrightness();
    void powerWithoutProfiles();
    void pictures();
};

void TestPowerPage::powerShowsBattery()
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

void TestPowerPage::powerDurations_data()
{
    QTest::addColumn<qlonglong>("seconds");
    QTest::addColumn<QString>("words");
    QTest::newRow("unknown") << 0LL << u"On battery"_s;
    QTest::newRow("seconds") << 20LL << u"On battery, less than a minute left"_s;
    QTest::newRow("one minute") << 60LL << u"On battery, 1 minute left"_s;
    QTest::newRow("almost an hour") << 3590LL << u"On battery, 1 hour left"_s;
    QTest::newRow("both") << 3660LL << u"On battery, 1 hour and 1 minute left"_s;
}

void TestPowerPage::powerDurations()
{
    QFETCH(const qlonglong, seconds);
    QFETCH(const QString, words);
    QVariantMap state = samples::powerState();
    state[u"SecondsToEmpty"_s] = seconds;
    m_services.load(u"Power"_s, state);
    open(u"PowerPage"_s);
    QTRY_COMPARE(text(u"batteryState"_s), words);
}

void TestPowerPage::powerWritesProfileAndBrightness()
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

void TestPowerPage::powerWithoutProfiles()
{
    QVariantMap state = samples::powerState();
    state[u"Profile"_s] = QString();
    state[u"Profiles"_s] = QStringList();
    state[u"HasBacklight"_s] = false;
    m_services.load(u"Power"_s, state);
    open(u"PowerPage"_s);
    QTRY_VERIFY(text(u"profileText"_s).startsWith(u"Power profiles are not available."_s));
    QVERIFY(item(u"profileControl"_s) == nullptr);
    QVERIFY(item(u"brightness"_s) == nullptr);
}

void TestPowerPage::pictures()
{
    takePictures(u"PowerPage"_s, u"power"_s);
}

int main(int argc, char *argv[])
{
    return runPageTest<TestPowerPage>(argc, argv);
}

#include "tst_powerpage.moc"
