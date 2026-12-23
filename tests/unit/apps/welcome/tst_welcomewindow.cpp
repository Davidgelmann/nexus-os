#include "apptest.h"

/// Loads the real application window.
class TestWelcomeWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.Welcome") != nullptr);
    }
};

QTEST_MAIN(TestWelcomeWindow)
#include "tst_welcomewindow.moc"
