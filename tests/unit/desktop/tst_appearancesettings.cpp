#include "appearancesettings.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestAppearanceSettings : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Keep the tests away from the developer's own settings.
        QVERIFY(m_config.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_config.path());
        QCoreApplication::setOrganizationName("nexus-os-tests");
        QCoreApplication::setApplicationName("appearance");
    }

    void init() { QSettings().clear(); }

    void usesDefaultsWithoutFile()
    {
        const AppearanceSettings settings;
        QCOMPARE(settings.colorMode(), AppearanceSettings::ColorMode::System);
        QVERIFY(!settings.reducedMotion());
    }

    void savesAndRestores()
    {
        {
            AppearanceSettings settings;
            const QSignalSpy spy(&settings, &AppearanceSettings::colorModeChanged);
            settings.setColorMode(AppearanceSettings::ColorMode::Dark);
            settings.setColorMode(AppearanceSettings::ColorMode::Dark);
            settings.setReducedMotion(true);
            QCOMPARE(spy.count(), 1);
        }
        const AppearanceSettings restored;
        QCOMPARE(restored.colorMode(), AppearanceSettings::ColorMode::Dark);
        QVERIFY(restored.reducedMotion());
    }

    void ignoresUnknownStoredMode()
    {
        QSettings().setValue("appearance/colorMode", "Neon");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Ignoring unknown colour mode"));
        const AppearanceSettings settings;
        QCOMPARE(settings.colorMode(), AppearanceSettings::ColorMode::System);
    }

    void readsStoredReducedMotion_data()
    {
        QTest::addColumn<QString>("stored");
        QTest::addColumn<bool>("expected");
        QTest::addColumn<bool>("valid");
        QTest::newRow("true") << "true" << true << true;
        QTest::newRow("false") << "false" << false << true;
        QTest::newRow("one") << "1" << true << true;
        QTest::newRow("zero") << "0" << false << true;
        QTest::newRow("unknown") << "maybe" << false << false;
    }

    void readsStoredReducedMotion()
    {
        QFETCH(QString, stored);
        QFETCH(bool, expected);
        QFETCH(bool, valid);
        QSettings().setValue("appearance/reducedMotion", stored);
        if (!valid) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Ignoring unknown reduced motion value"));
        }
        const AppearanceSettings settings;
        QCOMPARE(settings.reducedMotion(), expected);
    }

    void rejectsInvalidMode()
    {
        AppearanceSettings settings;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Rejecting invalid colour mode"));
        settings.setColorMode(static_cast<AppearanceSettings::ColorMode>(42));
        QCOMPARE(settings.colorMode(), AppearanceSettings::ColorMode::System);
    }

private:
    QTemporaryDir m_config;
};

QTEST_GUILESS_MAIN(TestAppearanceSettings)
#include "tst_appearancesettings.moc"
