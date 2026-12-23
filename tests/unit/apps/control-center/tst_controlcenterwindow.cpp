#include "apptest.h"

/// Loads the real application window.
class TestControlCenterWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.ControlCenter") != nullptr);
    }
};

QTEST_MAIN(TestControlCenterWindow)
#include "tst_controlcenterwindow.moc"
