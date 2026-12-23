#include "apptest.h"

/// Loads the real application window.
class TestStoreWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.Store") != nullptr);
    }
};

QTEST_MAIN(TestStoreWindow)
#include "tst_storewindow.moc"
