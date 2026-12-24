#include "applauncher.h"

#include <QDir>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Runs on a private bus with an application folder of its own.
class TestAppLauncher : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_work.filePath("data").toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", m_work.filePath("config").toLocal8Bit());
        qputenv("XDG_CACHE_HOME", m_work.filePath("cache").toLocal8Bit());
        QVERIFY(QDir().mkpath(m_work.filePath("data/applications")));
        // KDE lists only applications that a menu file includes.
        QVERIFY(QDir().mkpath(m_work.filePath("config/menus")));
        QFile menu(m_work.filePath("config/menus/applications.menu"));
        QVERIFY(menu.open(QIODevice::WriteOnly));
        menu.write("<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\"\n"
                   "\"http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd\">\n"
                   "<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>\n");
        menu.close();
        QFile file(m_work.filePath("data/applications/org.example.touch.desktop"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray folder = m_work.path().toLocal8Bit();
        file.write("[Desktop Entry]\nType=Application\nName=Touch\nExec=touch " + folder +
                   "/main\nActions=other;\n[Desktop Action other]\nName=Other\nExec=touch " + folder + "/other\n");
    }

    void reportsUnknownApplication()
    {
        AppLauncher launcher;
        const QSignalSpy failed(&launcher, &AppLauncher::failed);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No application"));
        QVERIFY(!launcher.launch(u"org.example.missing"_s));
        QCOMPARE(failed.count(), 1);
        QVERIFY(failed[0][0].toString().contains("org.example.missing"));
    }

    void reportsUnknownAction()
    {
        AppLauncher launcher;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No application"));
        QVERIFY(!launcher.launchAction(u"org.example.missing"_s, u"other"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("has no action"));
        QVERIFY(!launcher.launchAction(u"org.example.touch"_s, u"missing"_s));
    }

    void startsApplication()
    {
        AppLauncher launcher;
        QVERIFY(launcher.launch(u"org.example.touch.desktop"_s));
        QTRY_VERIFY(QFile::exists(m_work.filePath("main")));
        QVERIFY(!QFile::exists(m_work.filePath("other")));
        QVERIFY(launcher.launchAction(u"org.example.touch"_s, u"other"_s));
        QTRY_VERIFY(QFile::exists(m_work.filePath("other")));
    }

    void rejectsInvalidAddress()
    {
        AppLauncher launcher;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Not a valid address"));
        launcher.openUrl({});
    }

private:
    QTemporaryDir m_work;
};

QTEST_MAIN(TestAppLauncher)
#include "tst_applauncher.moc"
