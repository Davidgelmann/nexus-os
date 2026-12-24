#include "pagetest.h"

#include <QElapsedTimer>

using namespace Qt::StringLiterals;

/// The sound page.
class TestSoundPage : public PageTest
{
    Q_OBJECT

public:
    using PageTest::PageTest;

private Q_SLOTS:
    void soundWritesTypes();
    void soundSliderIgnoresEchoes();
    void soundAmplifiesOnlyOnRequest();
    void soundStreams();
    void pictures();
};

void TestSoundPage::soundWritesTypes()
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

void TestSoundPage::soundSliderIgnoresEchoes()
{
    open(u"SoundPage"_s);
    QTRY_VERIFY(item(u"outputVolume"_s) != nullptr);
    QQuickItem *slider = inside(u"outputVolume"_s, u"volume"_s);
    QTRY_COMPARE(slider->property("value").toDouble(), 0.45);
    QTest::qWait(500);
    // Showing the page and values from the service write nothing.
    m_services.change(u"Audio"_s, u"Volume"_s, 0.2);
    QTRY_COMPARE(slider->property("value").toDouble(), 0.2);
    QTest::qWait(200);
    QVERIFY(m_services.calls(u"Set"_s).isEmpty());

    const auto at = [&](double part) {
        return slider->mapToScene(QPointF(10 + ((slider->width() - 20) * part), slider->height() / 2)).toPoint();
    };
    QElapsedTimer dragging;
    dragging.start();
    QTest::mousePress(m_window, Qt::LeftButton, {}, at(0.2));
    for (int step = 1; step <= 40; ++step) {
        QTest::mouseMove(m_window, at(0.2 + (step * 0.01)));
        QTest::qWait(5);
        const double here = slider->property("value").toDouble();
        // A late report of an earlier position. Not after the last one: that
        // would be a change by someone else, which the slider has to show.
        if (step < 40) {
            m_services.change(u"Audio"_s, u"Volume"_s, 0.25);
        }
        QTest::qWait(5);
        QCOMPARE(slider->property("value").toDouble(), here);
    }
    const auto during = m_services.calls(u"Set"_s).size();
    // At most one for every 50 ms, however slow the computer is.
    const qint64 allowed = (dragging.elapsed() / 50) + 2;
    QVERIFY2(during > 1 && during <= allowed, qPrintable(u"%1 of %2"_s.arg(during).arg(allowed)));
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

void TestSoundPage::soundAmplifiesOnlyOnRequest()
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

void TestSoundPage::soundStreams()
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

void TestSoundPage::pictures()
{
    takePictures(u"SoundPage"_s, u"sound"_s);
}

int main(int argc, char *argv[])
{
    return runPageTest<TestSoundPage>(argc, argv);
}

#include "tst_soundpage.moc"
