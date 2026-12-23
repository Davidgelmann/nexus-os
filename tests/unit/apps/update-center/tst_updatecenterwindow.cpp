#include "apptest.h"

/// Loads the real application window.
class TestUpdateCenterWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.UpdateCenter") != nullptr);
    }
};

QTEST_MAIN(TestUpdateCenterWindow)
#include "tst_updatecenterwindow.moc"
