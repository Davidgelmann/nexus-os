#include "osdservice.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestOsdService : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsLevels()
    {
        OsdService osd;
        QSignalSpy shown(&osd, &OsdService::shown);
        osd.volumeChanged(30);
        QVERIFY(osd.hasLevel());
        QCOMPARE(osd.level(), 30);
        QCOMPARE(osd.maximum(), 100);
        QCOMPARE(osd.glyph(), u"volume-low"_s);
        osd.volumeChanged(120, 150);
        QCOMPARE(osd.level(), 120);
        QCOMPARE(osd.maximum(), 150);
        QCOMPARE(osd.glyph(), u"volume"_s);
        // The same value again still shows the display.
        osd.volumeChanged(120, 150);
        QCOMPARE(shown.size(), 3);
        osd.microphoneVolumeChanged(0);
        QCOMPARE(osd.glyph(), u"microphone-muted"_s);
        QCOMPARE(osd.level(), 0);
    }

    void survivesOddValues()
    {
        OsdService osd;
        osd.volumeChanged(-5, 0);
        QCOMPARE(osd.level(), 0);
        QVERIFY(osd.maximum() > 0);
        osd.brightnessChanged(900);
        QCOMPARE(osd.level(), 100);
        osd.showText(u"/dev/zero"_s, u"a\n"_s + QString(5000, u'x'));
        QVERIFY(osd.iconName().isEmpty());
        QVERIFY(osd.text().size() <= 200);
        QVERIFY(!osd.hasLevel());
    }

    void namesTheScreenOnlyIfThereAreMore()
    {
        OsdService osd;
        osd.screenBrightnessChanged(50, u"one"_s, u"Laptop"_s, 0, {});
        QCOMPARE(osd.text(), u"Brightness"_s);
        osd.screenBrightnessChanged(60, u"two"_s, u"Monitor"_s, 1, {});
        QCOMPARE(osd.text(), u"Monitor"_s);
    }

    void showsText()
    {
        OsdService osd;
        osd.kbdLayoutChanged(u"Deutsch"_s);
        QCOMPARE(osd.text(), u"Deutsch"_s);
        QVERIFY(!osd.hasLevel());
        osd.wifiEnabledChanged(false);
        QCOMPARE(osd.text(), u"Wi-Fi off"_s);
        QCOMPARE(osd.iconName(), u"network-wireless-off"_s);
    }
};

QTEST_MAIN(TestOsdService)
#include "tst_osdservice.moc"
