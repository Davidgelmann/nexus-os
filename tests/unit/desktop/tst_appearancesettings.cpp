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
        QVERIFY(!settings.reducedTransparency());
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
            const QSignalSpy transparencySpy(&settings, &AppearanceSettings::reducedTransparencyChanged);
            settings.setReducedTransparency(true);
            settings.setReducedTransparency(true);
            QCOMPARE(transparencySpy.count(), 1);
        }
        const AppearanceSettings restored;
        QCOMPARE(restored.colorMode(), AppearanceSettings::ColorMode::Dark);
        QVERIFY(restored.reducedMotion());
        QVERIFY(restored.reducedTransparency());
    }

    void ignoresUnknownStoredMode()
    {
        QSettings().setValue("appearance/colorMode", "Neon");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Ignoring unknown colour mode"));
        const AppearanceSettings settings;
        QCOMPARE(settings.colorMode(), AppearanceSettings::ColorMode::System);
    }

    void readsStoredFlags_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("stored");
        QTest::addColumn<bool>("expected");
        QTest::addColumn<bool>("valid");
        for (const char *key : {"reducedMotion", "reducedTransparency"}) {
            const QString path = QStringLiteral("appearance/%1").arg(key);
            QTest::addRow("%s true", key) << path << "true" << true << true;
            QTest::addRow("%s false", key) << path << "false" << false << true;
            QTest::addRow("%s one", key) << path << "1" << true << true;
            QTest::addRow("%s zero", key) << path << "0" << false << true;
            QTest::addRow("%s unknown", key) << path << "maybe" << false << false;
        }
    }

    void readsStoredFlags()
    {
        QFETCH(QString, key);
        QFETCH(QString, stored);
        QFETCH(bool, expected);
        QFETCH(bool, valid);
        QSettings().setValue(key, stored);
        if (!valid) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Ignoring unknown value of \"" + key));
        }
        const AppearanceSettings settings;
        const bool isMotion = key.endsWith("reducedMotion");
        QCOMPARE(settings.reducedMotion(), isMotion && expected);
        QCOMPARE(settings.reducedTransparency(), !isMotion && expected);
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
