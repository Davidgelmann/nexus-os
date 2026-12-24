#include "appearancewriter.h"
#include "desktopcolorscheme.h"
#include "shellsettings.h"

#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Saving the appearance and switching other applications.
class TestAppearance : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void shellSettingsFollowTheWriter()
    {
        const QTemporaryDir directory;
        const QString path = directory.filePath(u"nexus-os"_s);
        const ShellSettings shell(path);
        QCOMPARE(shell.colorMode(), 0);

        AppearanceWriter writer(path);
        QVERIFY(writer.setColorMode(2));
        QVERIFY(writer.setReducedMotion(true));
        QVERIFY(writer.setReducedTransparency(true));
        QTRY_COMPARE(shell.colorMode(), 2);
        QTRY_VERIFY(shell.reducedMotion());
        QTRY_VERIFY(shell.reducedTransparency());
        QVERIFY(writer.setReducedMotion(false));
        QTRY_VERIFY(!shell.reducedMotion());

        // The name is what nexus-shell stores too.
        const QSettings file(path + u"/nexus-shell.conf"_s, QSettings::IniFormat);
        QCOMPARE(file.value(u"appearance/colorMode"_s).toString(), u"Dark"_s);
    }

    void keepsOtherSettings()
    {
        const QTemporaryDir directory;
        {
            QSettings file(directory.filePath(u"nexus-shell.conf"_s), QSettings::IniFormat);
            file.setValue(u"other/key"_s, 7);
        }
        AppearanceWriter writer(directory.path());
        QVERIFY(writer.setColorMode(1));
        const QSettings file(directory.filePath(u"nexus-shell.conf"_s), QSettings::IniFormat);
        QCOMPARE(file.value(u"other/key"_s).toInt(), 7);
    }

    void rejectsUnknownModes()
    {
        const QTemporaryDir directory;
        AppearanceWriter writer(directory.path());
        QTest::ignoreMessage(QtWarningMsg, "Rejecting invalid colour mode 3");
        QVERIFY(!writer.setColorMode(3));
        QTest::ignoreMessage(QtWarningMsg, "Rejecting invalid colour mode -1");
        QVERIFY(!writer.setColorMode(-1));
        QVERIFY(!QFile::exists(directory.filePath(u"nexus-shell.conf"_s)));
    }

    void reportsAFolderThatCannotBeWritten()
    {
        const QTemporaryDir directory;
        // A file where the folder should be also stops root, unlike permissions.
        QFile blocker(directory.filePath(u"blocker"_s));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        AppearanceWriter writer(blocker.fileName());
        const QSignalSpy failed(&writer, &AppearanceWriter::failed);
        QVERIFY(!writer.setColorMode(1));
        QCOMPARE(failed.count(), 1);
    }

    void callsPlasmaWithTheScheme()
    {
        const QTemporaryDir directory;
        const QString program = script(directory, "printf '%s' \"$*\" > \"$0.out\"\n");
        DesktopColorScheme scheme(program);
        QVERIFY(scheme.available());
        const QSignalSpy applied(&scheme, &DesktopColorScheme::applied);
        scheme.apply(true);
        QTRY_COMPARE(applied.count(), 1);
        QCOMPARE(read(program + u".out"_s), "BreezeDark");
        scheme.apply(false);
        QTRY_COMPARE(applied.count(), 2);
        QCOMPARE(read(program + u".out"_s), "BreezeLight");
    }

    /// Two programs at once could finish in the wrong order.
    void theLastChoiceWins()
    {
        const QTemporaryDir directory;
        const QString program =
            script(directory, "[ \"$1\" = BreezeDark ] && sleep 0.3\nprintf '%s ' \"$1\" >> \"$0.out\"\n");
        DesktopColorScheme scheme(program);
        const QSignalSpy applied(&scheme, &DesktopColorScheme::applied);
        scheme.apply(true);
        scheme.apply(true);
        scheme.apply(false);
        QTRY_COMPARE(applied.count(), 2);
        QCOMPARE(read(program + u".out"_s), "BreezeDark BreezeLight ");
    }

    void reportsAFailure()
    {
        const QTemporaryDir directory;
        DesktopColorScheme failing(script(directory, "exit 1\n"));
        const QSignalSpy failed(&failing, &DesktopColorScheme::failed);
        failing.apply(true);
        QTRY_COMPARE(failed.count(), 1);

        DesktopColorScheme missing(directory.filePath(u"missing"_s));
        const QSignalSpy missed(&missing, &DesktopColorScheme::failed);
        missing.apply(true);
        QTRY_COMPARE(missed.count(), 1);
    }

    void doesNothingWithoutPlasma()
    {
        DesktopColorScheme scheme{QString()};
        QVERIFY(!scheme.available());
        const QSignalSpy failed(&scheme, &DesktopColorScheme::failed);
        scheme.apply(true);
        QCOMPARE(failed.count(), 0);
    }

private:
    static QString script(const QTemporaryDir &directory, const QByteArray &body)
    {
        QFile file(directory.filePath(u"tool"_s));
        if (!file.open(QIODevice::WriteOnly)) {
            return {};
        }
        file.write("#!/bin/sh\n" + body);
        file.close();
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return file.fileName();
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_GUILESS_MAIN(TestAppearance)
#include "tst_appearance.moc"
