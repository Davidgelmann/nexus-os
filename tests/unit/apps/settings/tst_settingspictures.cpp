#include "appearancewriter.h"
#include "shellsettings.h"
#include "windowtest.h"

using namespace Qt::StringLiterals;
using namespace windowtest;

/// Pictures of the pages without a NEXUS service, for review by a person.
class TestSettingsPictures : public QObject
{
    Q_OBJECT

public:
    explicit TestSettingsPictures(const QString &address)
        : m_address(address)
        , m_mockBus(QDBusConnection::connectToBus(address, u"mocks"_s))
    {
    }

private Q_SLOTS:
    void rendersPages_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QSize>("size");
        QTest::newRow("light") << 1 << QString() << QSize(1080, 720);
        QTest::newRow("dark") << 2 << u"-dark"_s << QSize(1080, 720);
        QTest::newRow("narrow") << 2 << u"-narrow"_s << QSize(480, 900);
    }

    void rendersPages()
    {
        QFETCH(const int, mode);
        QFETCH(const QString, name);
        QFETCH(const QSize, size);
        const Mocks mocks(m_mockBus);
        MockServices nexus(m_address);
        nexus.load(u"Hardware"_s,
                   {{u"Summary"_s, QVariantMap{{u"vendor"_s, u"Example"_s},
                                               {u"model"_s, u"Notebook 14"_s},
                                               {u"cpuModel"_s, u"AMD Ryzen 7 7840U"_s},
                                               {u"memoryBytes"_s, qulonglong(16) << 30},
                                               {u"kernel"_s, u"7.0.0-22-generic"_s}}},
                    {u"Devices"_s, QVariant::fromValue(Dictionaries{{{u"id"_s, u"1"_s},
                                                                     {u"class"_s, u"gpu"_s},
                                                                     {u"vendor"_s, u"AMD"_s},
                                                                     {u"model"_s, u"Radeon 780M"_s}}})}});
        QVERIFY(nexus.start());
        ShellSettings(configFolder())
            .setPinnedApps({u"dolphin"_s, u"firefox"_s, u"konsole"_s, u"kate"_s, u"org.example.Removed"_s});
        writeLayouts();

        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Settings");
        QVERIFY(window != nullptr);
        AppearanceWriter writer(configFolder());
        const QStringList pages{u"appearance"_s,   u"desktop"_s, u"notifications"_s, u"input"_s,
                                u"applications"_s, u"region"_s,  u"about"_s};
        QVERIFY(writer.setColorMode(mode));
        window->resize(size);
        for (const QString &page : pages) {
            openPage(window, page);
            settle(window);
            QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-"_s + page + name));
            QQuickItem *flickable = apptest::findByName(window, page + u"Page"_s);
            const double hidden = flickable->property("contentHeight").toDouble() - flickable->height();
            if (hidden > 1) {
                flickable->setProperty("contentY", hidden);
                settle(window);
                QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-"_s + page + name + u"-end"_s));
                flickable->setProperty("contentY", 0);
            }
        }
        if (name != "-dark"_L1) {
            return;
        }
        openPage(window, u"input"_s);
        settle(window);
        apptest::click(apptest::findByName(window, u"addLayout"_s));
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-picker-dark"_s));
        QTest::keyClick(window, Qt::Key_Escape);
        openPage(window, u"about"_s);
        settle(window);
        apptest::click(apptest::findByName(window, u"renameComputer"_s));
        settle(window);
        QVERIFY(apptest::savePicture(window, SCREENSHOT_DIR, u"settings-rename-dark"_s));
    }

private:
    static void writeLayouts()
    {
        QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kxkbrc"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[Layout]\nUse=true\nLayoutList=us,de\nVariantList=,nodeadkeys\n");
    }

    QString m_address;
    QDBusConnection m_mockBus;
};

int main(int argc, char *argv[])
{
    return windowtest::run<TestSettingsPictures>(argc, argv);
}

#include "tst_settingspictures.moc"
