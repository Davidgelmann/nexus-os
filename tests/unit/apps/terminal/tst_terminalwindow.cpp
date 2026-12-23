#include "apptest.h"

/// Loads the real application window.
class TestTerminalWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.Terminal") != nullptr);
    }
};

QTEST_MAIN(TestTerminalWindow)
#include "tst_terminalwindow.moc"
