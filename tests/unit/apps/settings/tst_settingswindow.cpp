#include "apptest.h"

/// Loads the real application window.
class TestSettingsWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.Settings") != nullptr);
    }
};

QTEST_MAIN(TestSettingsWindow)
#include "tst_settingswindow.moc"
