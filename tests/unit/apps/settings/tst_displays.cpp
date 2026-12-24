#include "displaysettings.h"
#include "fakedisplays.h"
#include "kscreenbackend.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

QRect placeOf(const DisplayConfig &config, int id)
{
    for (const DisplayState &display : config) {
        if (display.id == id) {
            return display.geometry();
        }
    }
    return {};
}

DisplayState third()
{
    DisplayState display = FakeDisplays::two().constLast();
    display.id = 3;
    display.name = u"HDMI-1"_s;
    display.position = {3840, 0};
    return display;
}

bool overlaps(const DisplayConfig &config)
{
    for (const DisplayState &one : config) {
        for (const DisplayState &other : config) {
            if (one.id != other.id && one.isPlaced() && other.isPlaced() &&
                one.geometry().intersects(other.geometry())) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

/// Arrangement of displays, the edit and confirm steps, and the real backend
/// where a compositor is running.
class TestDisplays : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void geometryFollowsScaleAndRotation()
    {
        DisplayState display = FakeDisplays::two().constFirst();
        QCOMPARE(display.geometry(), QRect(0, 0, 1920, 1080));
        display.scale = 1.5;
        QCOMPARE(display.geometry(), QRect(0, 0, 1280, 720));
        display.rotation = 2;
        QCOMPARE(display.geometry(), QRect(0, 0, 720, 1280));
        display.modeId = u"missing"_s;
        QVERIFY(display.geometry().isEmpty());
        QVERIFY(!display.isPlaced());
    }

    void aGoodArrangementStays()
    {
        const DisplayConfig config = FakeDisplays::two();
        QCOMPARE(arrangement::arranged(config), config);
    }

    void closesGapsAndOverlaps()
    {
        DisplayConfig config = FakeDisplays::two();
        config[1].position = {2500, 0};
        QCOMPARE(placeOf(arrangement::arranged(config), 2).topLeft(), QPoint(1920, 0));
        config[1].position = {1500, 0};
        QCOMPARE(placeOf(arrangement::arranged(config), 2).topLeft(), QPoint(1920, 0));
        // Meeting only at a corner is not enough for the pointer.
        config[1].position = {1920, 1080};
        const DisplayConfig corner = arrangement::arranged(config);
        QVERIFY(!overlaps(corner));
        QVERIFY(placeOf(corner, 2).topLeft() != QPoint(1920, 1080));
    }

    void movesToEverySide_data()
    {
        QTest::addColumn<QPoint>("wanted");
        QTest::addColumn<QPoint>("moved");
        QTest::addColumn<QPoint>("other");
        QTest::newRow("left") << QPoint(-1900, 20) << QPoint(0, 0) << QPoint(1920, 0);
        QTest::newRow("above") << QPoint(10, -1100) << QPoint(0, 0) << QPoint(0, 1080);
        QTest::newRow("below") << QPoint(-15, 1000) << QPoint(0, 1080) << QPoint(0, 0);
        QTest::newRow("lower right") << QPoint(1900, 400) << QPoint(1920, 400) << QPoint(0, 0);
    }

    void movesToEverySide()
    {
        QFETCH(const QPoint, wanted);
        QFETCH(const QPoint, moved);
        QFETCH(const QPoint, other);
        const DisplayConfig config = arrangement::moved(FakeDisplays::two(), 2, wanted);
        QCOMPARE(placeOf(config, 2).topLeft(), moved);
        QCOMPARE(placeOf(config, 1).topLeft(), other);
    }

    void threeDisplaysNeverOverlap()
    {
        DisplayConfig config = FakeDisplays::two();
        config.append(third());
        // The middle one leaves a gap that the third one closes.
        config = arrangement::moved(config, 2, {0, 1080});
        QVERIFY(!overlaps(config));
        QCOMPARE(placeOf(config, 3).topLeft(), QPoint(1920, 0));
        // Between two others there is no room.
        config = arrangement::moved(config, 2, {1900, 0});
        QVERIFY(!overlaps(config));
    }

    void neighboursFollowANewSize()
    {
        DisplaySettings settings(new FakeDisplays(FakeDisplays::two()));
        settings.load();
        settings.setScale(1, 1.5);
        QCOMPARE(placeOf(settings.config(), 2).topLeft(), QPoint(1280, 0));
        settings.setRotation(1, 2);
        QCOMPARE(placeOf(settings.config(), 2).topLeft(), QPoint(720, 0));
    }

    void resolutionKeepsTheRefreshRate()
    {
        DisplaySettings settings(new FakeDisplays(FakeDisplays::two()));
        settings.load();
        settings.setResolution(2, u"1280x720"_s);
        QCOMPARE(settings.config().at(1).modeId, u"4"_s);
        settings.setResolution(1, u"1280x720"_s);
        QCOMPARE(settings.config().at(0).modeId, u"3"_s);
        settings.setResolution(1, u"9999x1"_s);
        QCOMPARE(settings.config().at(0).modeId, u"3"_s);
        settings.setMode(1, u"unknown"_s);
        QCOMPARE(settings.config().at(0).modeId, u"3"_s);
    }

    void oneDisplayStaysOn()
    {
        DisplaySettings settings(new FakeDisplays(FakeDisplays::two()));
        const QSignalSpy failed(&settings, &DisplaySettings::failed);
        settings.load();
        settings.setEnabled(1, false);
        QVERIFY(!settings.config().at(0).enabled);
        // The other one takes over and moves to the corner.
        QVERIFY(settings.config().at(1).primary);
        QCOMPARE(placeOf(settings.config(), 2).topLeft(), QPoint(0, 0));
        settings.setEnabled(2, false);
        QCOMPARE(failed.count(), 1);
        QVERIFY(settings.config().at(1).enabled);
    }

    void placesBesideAnotherDisplay()
    {
        DisplaySettings settings(new FakeDisplays(FakeDisplays::two()));
        settings.load();
        settings.place(2, u"above"_s, 1);
        QCOMPARE(placeOf(settings.config(), 2).topLeft(), QPoint(0, 0));
        QCOMPARE(placeOf(settings.config(), 1).topLeft(), QPoint(0, 1080));
        settings.reset();
        QVERIFY(!settings.modified());
    }

    void keepsConfirmedSettings()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        settings.load();
        settings.setScale(1, 2);
        QVERIFY(settings.modified());
        settings.apply();
        QVERIFY(settings.confirming());
        QCOMPARE(settings.secondsLeft(), 15);
        settings.keep();
        QVERIFY(!settings.confirming());
        QVERIFY(!settings.modified());
        QCOMPARE(backend->applications.size(), 1);
        QCOMPARE(backend->config.at(0).scale, 2.0);
    }

    void goesBackWithoutAnAnswer()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        const QSignalSpy reverted(&settings, &DisplaySettings::reverted);
        settings.load();
        settings.setScale(1, 2);
        settings.apply();
        // The real countdown, because it is what protects the user.
        QTRY_COMPARE_WITH_TIMEOUT(reverted.count(), 1, 17000);
        QCOMPARE(settings.secondsLeft(), 0);
        QCOMPARE(backend->config, FakeDisplays::two());
        QVERIFY(!settings.modified());
        QVERIFY(!settings.confirming());
    }

    void goesBackAfterADisplayWasUnplugged()
    {
        DisplayConfig config = FakeDisplays::two();
        config[0].enabled = false;
        config[0].primary = false;
        config[1].primary = true;
        config[1].position = {0, 0};
        auto *backend = new FakeDisplays(config);
        DisplaySettings settings(backend);
        const QSignalSpy failed(&settings, &DisplaySettings::failed);
        const QSignalSpy reverted(&settings, &DisplaySettings::reverted);
        settings.load();
        settings.setScale(2, 2);
        settings.apply();
        QVERIFY(settings.confirming());
        // Only the display that was off is left.
        backend->config.removeLast();
        Q_EMIT backend->changed();
        QVERIFY(settings.confirming());
        settings.revert();
        QCOMPARE(reverted.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(backend->config.size(), 1);
        QCOMPARE(backend->config.at(0).id, 1);
        QVERIFY(backend->config.at(0).enabled);
        QVERIFY(!settings.modified());
    }

    void triesAgainToGoBack()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        const QSignalSpy failed(&settings, &DisplaySettings::failed);
        const QSignalSpy reverted(&settings, &DisplaySettings::reverted);
        settings.load();
        settings.setScale(1, 2);
        settings.apply();
        backend->failures = 2;
        settings.revert();
        QVERIFY(settings.applying());
        QTRY_COMPARE(reverted.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(backend->config, FakeDisplays::two());

        // Gives up after some time and says so.
        settings.setScale(1, 2);
        settings.apply();
        backend->failures = 100;
        settings.revert();
        QTRY_COMPARE(reverted.count(), 2);
        QCOMPARE(failed.count(), 1);
        QVERIFY(!settings.applying());
        QCOMPARE(backend->failures, 100 - DisplaySettings::RevertAttempts);
        // Shows what is really set.
        QCOMPARE(settings.config().at(0).scale, 2.0);
    }

    /// The picture can be gone although the service never said that it worked.
    void countsDownWithoutAnAnswer()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        settings.setAnswerLimit(std::chrono::milliseconds(50));
        const QSignalSpy failed(&settings, &DisplaySettings::failed);
        settings.load();
        settings.setScale(1, 2);
        backend->silent = true;
        settings.apply();
        QVERIFY(settings.applying());
        QTRY_VERIFY(settings.confirming());
        settings.revert();
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!settings.applying());
        QCOMPARE(backend->applications.last(), FakeDisplays::two());

        // A refusal that comes late ends the question.
        settings.reset();
        settings.setScale(1, 3);
        settings.apply();
        QTRY_VERIFY(settings.confirming());
        Q_EMIT backend->applied(u"no"_s);
        QVERIFY(!settings.confirming());
        QCOMPARE(failed.count(), 2);
    }

    void aCopyDoesNotStayWithoutItsSource()
    {
        DisplayConfig config = FakeDisplays::two();
        config[1].mirrorOf = 1;
        DisplaySettings settings(new FakeDisplays(config));
        settings.load();
        settings.setEnabled(1, false);
        QCOMPARE(settings.config().at(1).mirrorOf, 0);
        QVERIFY(settings.config().at(1).primary);
        QCOMPARE(placeOf(settings.config(), 2).topLeft(), QPoint(0, 0));
    }

    void reportsARefusedChange()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        const QSignalSpy failed(&settings, &DisplaySettings::failed);
        settings.load();
        settings.setScale(1, 2);
        backend->error = u"no"_s;
        settings.apply();
        QCOMPARE(failed.count(), 1);
        QVERIFY(!settings.confirming());
        // The choice stays, so the user can change it and try again.
        QVERIFY(settings.modified());
    }

    void followsChangesFromOutside()
    {
        auto *backend = new FakeDisplays(FakeDisplays::two());
        DisplaySettings settings(backend);
        settings.load();
        settings.setScale(1, 2);
        // A new display makes the unfinished choice worthless.
        backend->config.append(third());
        Q_EMIT backend->changed();
        QCOMPARE(settings.displays().size(), 3);
        QVERIFY(!settings.modified());
    }

    void saysWhyThereAreNone()
    {
        DisplaySettings settings(new FakeDisplays({}));
        settings.load();
        QVERIFY(!settings.ready());
        QCOMPARE(settings.unavailableReason(), u"no backend"_s);
    }

    /// Runs only inside a compositor with libkscreen's plugins. See README.md.
    void changesARealCompositor()
    {
        if (!QGuiApplication::platformName().startsWith("wayland"_L1)) {
            QSKIP("Needs KWin and the package libkscreen-bin");
        }
        DisplaySettings settings(new KScreenBackend);
        const QSignalSpy failed(&settings, &DisplaySettings::failed);
        const QSignalSpy reverted(&settings, &DisplaySettings::reverted);
        settings.load();
        QTRY_VERIFY2(settings.ready(), qPrintable(settings.unavailableReason()));
        QCOMPARE(settings.config().size(), 2);
        const DisplayConfig before = settings.config();
        const int first = before.at(0).id;
        const int second = before.at(1).id;

        settings.setScale(first, 1.5);
        settings.setRotation(second, 2);
        settings.setPrimary(second);
        settings.place(second, u"below"_s, first);
        settings.apply();
        QTRY_VERIFY(settings.confirming());
        settings.keep();

        // Reads what KWin made of it.
        DisplaySettings again(new KScreenBackend);
        again.load();
        QTRY_VERIFY(again.ready());
        QCOMPARE(again.config().at(0).scale, 1.5);
        QCOMPARE(again.config().at(1).rotation, 2);
        QVERIFY(again.config().at(1).primary);
        QCOMPARE(again.config().at(1).position.y(), again.config().at(0).geometry().height());

        again.setEnabled(first, false);
        again.apply();
        QTRY_VERIFY(again.confirming());
        again.revert();
        const QSignalSpy restored(&again, &DisplaySettings::reverted);
        QTRY_COMPARE(restored.count(), 1);
        again.load();
        QTRY_VERIFY(again.config().at(0).enabled);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(reverted.count(), 0);
    }
};

QTEST_MAIN(TestDisplays)
#include "tst_displays.moc"
