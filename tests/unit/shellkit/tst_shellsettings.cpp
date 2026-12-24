#include "shellsettings.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestShellSettings : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_work = std::make_unique<QTemporaryDir>();
        QVERIFY(m_work->isValid());
    }

    void usesDefaultsWithoutFiles()
    {
        // The folder does not exist yet either.
        const ShellSettings settings(m_work->filePath("new/nexus-os"));
        QCOMPARE(settings.colorMode(), 0);
        QVERIFY(!settings.reducedMotion());
        QVERIFY(!settings.reducedTransparency());
        QVERIFY(settings.isPinned("org.kde.dolphin"));
        QVERIFY(!settings.dockAutoHide());
        QCOMPARE(settings.dockIconSize(), 48);
        QVERIFY(!settings.doNotDisturb());
        QVERIFY(settings.backgroundPicture().isEmpty());
        QVERIFY(QFile::exists(m_work->filePath("new/nexus-os")));
    }

    void readsAppearance()
    {
        QVERIFY(write("nexus-shell.conf", "[appearance]\ncolorMode=Dark\nreducedMotion=1\nreducedTransparency=true\n"));
        const ShellSettings settings(m_work->path());
        QCOMPARE(settings.colorMode(), 2);
        QVERIFY(settings.reducedMotion());
        QVERIFY(settings.reducedTransparency());
    }

    void ignoresInvalidValues()
    {
        QVERIFY(write("nexus-shell.conf", "[appearance]\ncolorMode=Neon\nreducedMotion=maybe\n"));
        QVERIFY(write("desktop.conf",
                      "[dock]\nautoHide=perhaps\niconSize=big\n[background]\npicture=/does/not/exist.png\n"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("unknown colour mode \"Neon\""));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("reducedMotion.*\"maybe\""));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("autoHide.*\"perhaps\""));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not a number"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not a readable file"));
        const ShellSettings settings(m_work->path());
        QCOMPARE(settings.colorMode(), 0);
        QVERIFY(!settings.reducedMotion());
        QVERIFY(!settings.dockAutoHide());
        QCOMPARE(settings.dockIconSize(), 48);
        QVERIFY(settings.backgroundPicture().isEmpty());
    }

    void clampsIconSize_data()
    {
        QTest::addColumn<int>("size");
        QTest::addColumn<int>("expected");
        QTest::newRow("too small") << 1 << 32;
        QTest::newRow("smallest") << 32 << 32;
        QTest::newRow("normal") << 60 << 60;
        QTest::newRow("largest") << 96 << 96;
        QTest::newRow("too large") << 5000 << 96;
        QTest::newRow("negative") << -48 << 32;
    }

    void clampsIconSize()
    {
        QFETCH(int, size);
        QFETCH(int, expected);
        {
            ShellSettings settings(m_work->path());
            settings.setDockIconSize(size);
            QCOMPARE(settings.dockIconSize(), expected);
        }
        QCOMPARE(ShellSettings(m_work->path()).dockIconSize(), expected);
        QVERIFY(write("desktop.conf", "[dock]\niconSize=" + QByteArray::number(size) + "\n"));
        QCOMPARE(ShellSettings(m_work->path()).dockIconSize(), expected);
    }

    void cleansPinnedApps()
    {
        ShellSettings settings(m_work->path());
        const QSignalSpy spy(&settings, &ShellSettings::pinnedAppsChanged);
        settings.setPinnedApps({"a", "", "/etc/passwd", "b", "a"});
        QCOMPARE(settings.pinnedApps(), QStringList({"a", "b"}));
        settings.setPinned("c", true);
        settings.setPinned("c", true);
        settings.setPinned("a", false);
        QCOMPARE(settings.pinnedApps(), QStringList({"b", "c"}));
        QCOMPARE(spy.count(), 3);
        QCOMPARE(ShellSettings(m_work->path()).pinnedApps(), QStringList({"b", "c"}));
    }

    void keepsAnEmptyDock()
    {
        ShellSettings(m_work->path()).setPinnedApps({});
        QCOMPARE(ShellSettings(m_work->path()).pinnedApps(), QStringList());
    }

    void followsAnotherInstance()
    {
        ShellSettings one(m_work->path());
        ShellSettings other(m_work->path());
        QSignalSpy size(&other, &ShellSettings::dockIconSizeChanged);
        QSignalSpy hidden(&other, &ShellSettings::dockAutoHideChanged);
        QSignalSpy disturb(&one, &ShellSettings::doNotDisturbChanged);
        // The first save creates the file, the later ones replace it.
        one.setDockIconSize(64);
        QVERIFY(size.wait(5000));
        QCOMPARE(other.dockIconSize(), 64);
        one.setDockAutoHide(true);
        QVERIFY(hidden.wait(5000));
        QVERIFY(other.dockAutoHide());
        // And back in the other direction.
        other.setDoNotDisturb(true);
        QVERIFY(disturb.wait(5000));
        QVERIFY(one.doNotDisturb());
        QCOMPARE(one.dockIconSize(), 64);
    }

    void followsReplacedFile()
    {
        QVERIFY(write("nexus-shell.conf", "[appearance]\ncolorMode=Light\n"));
        const ShellSettings settings(m_work->path());
        QSignalSpy spy(&settings, &ShellSettings::appearanceChanged);
        // Twice, because replacing a file ends the watch on the old one.
        for (const auto &[name, mode] : {std::pair{"Dark", 2}, std::pair{"Light", 1}, std::pair{"System", 0}}) {
            QVERIFY(write("new", "[appearance]\ncolorMode=" + QByteArray(name) + "\n"));
            QCOMPARE(std::rename(qPrintable(m_work->filePath("new")), qPrintable(m_work->filePath("nexus-shell.conf"))),
                     0);
            QVERIFY(spy.wait(5000));
            QCOMPARE(settings.colorMode(), mode);
        }
    }

    void followsRemovedFile()
    {
        QVERIFY(write("nexus-shell.conf", "[appearance]\ncolorMode=Dark\n"));
        const ShellSettings settings(m_work->path());
        QCOMPARE(settings.colorMode(), 2);
        QSignalSpy spy(&settings, &ShellSettings::appearanceChanged);
        QVERIFY(QFile::remove(m_work->filePath("nexus-shell.conf")));
        QVERIFY(spy.wait(5000));
        QCOMPARE(settings.colorMode(), 0);
    }

    void staysQuietWithoutChange()
    {
        QVERIFY(write("desktop.conf", "[dock]\niconSize=64\n"));
        ShellSettings settings(m_work->path());
        const QSignalSpy spy(&settings, &ShellSettings::dockIconSizeChanged);
        QVERIFY(write("desktop.conf", "[dock]\niconSize=64\n; a comment\n"));
        QTest::qWait(200);
        QCOMPARE(spy.count(), 0);
        settings.setDockIconSize(64);
        QCOMPARE(spy.count(), 0);
    }

    void storesBackgroundPicture()
    {
        const QString name = u"50% #1 größe.png"_s;
        QVERIFY(write(name, "x"));
        const QUrl picture = QUrl::fromLocalFile(m_work->filePath(name));
        ShellSettings settings(m_work->path());
        const QSignalSpy spy(&settings, &ShellSettings::backgroundPictureChanged);
        settings.setBackgroundPicture(picture);
        settings.setBackgroundPicture(picture);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(ShellSettings(m_work->path()).backgroundPicture(), picture);
        settings.setBackgroundPicture({});
        QCOMPARE(spy.count(), 2);
        QVERIFY(ShellSettings(m_work->path()).backgroundPicture().isEmpty());
    }

    void rejectsBackgroundPicture_data()
    {
        QTest::addColumn<QUrl>("picture");
        QTest::newRow("web address") << QUrl("https://example.org/picture.png");
        QTest::newRow("missing") << QUrl("file:///does/not/exist.png");
        QTest::newRow("folder") << QUrl("file:///usr");
        QTest::newRow("relative") << QUrl("picture.png");
        QTest::newRow("resource") << QUrl("qrc:/picture.png");
    }

    void rejectsBackgroundPicture()
    {
        QFETCH(QUrl, picture);
        ShellSettings settings(m_work->path());
        const QSignalSpy spy(&settings, &ShellSettings::backgroundPictureChanged);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Rejecting a background picture"));
        settings.setBackgroundPicture(picture);
        QCOMPARE(spy.count(), 0);
        QVERIFY(settings.backgroundPicture().isEmpty());
        QVERIFY(!QFile::exists(m_work->filePath("desktop.conf")));
    }

    void ignoresRelativeBackgroundPicture()
    {
        QVERIFY(write("desktop.conf", "[background]\npicture=desktop.conf\n"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not a readable file"));
        QVERIFY(ShellSettings(m_work->path()).backgroundPicture().isEmpty());
    }

private:
    [[nodiscard]] bool write(const QString &name, const QByteArray &contents) const
    {
        QFile file(m_work->filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    }

    std::unique_ptr<QTemporaryDir> m_work;
};

QTEST_GUILESS_MAIN(TestShellSettings)
#include "tst_shellsettings.moc"
