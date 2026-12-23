#include "apptest.h"

/// Loads the real application window.
class TestFilesWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void loads()
    {
        const apptest::TemporaryHome home;
        QQmlApplicationEngine engine;
        QVERIFY(apptest::loadWindow(engine, "Nexus.Files") != nullptr);
    }
};

QTEST_MAIN(TestFilesWindow)
#include "tst_fileswindow.moc"
