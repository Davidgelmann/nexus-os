#include "keyboardlayouts.h"
#include "mockobject.h"
#include "mockservices.h"
#include "pointerdevices.h"

#include <KConfig>
#include <KConfigGroup>

#include <QBuffer>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

QString devicePath(const QString &sysName)
{
    return u"/org/kde/KWin/InputDevice"_s + (sysName.isEmpty() ? QString() : u'/' + sysName);
}

QVariantMap device(const QString &name, bool touchpad)
{
    return {{u"name"_s, name},
            {u"pointer"_s, true},
            {u"touchpad"_s, touchpad},
            {u"supportsPointerAcceleration"_s, true},
            {u"pointerAcceleration"_s, 0.0},
            {u"supportsNaturalScroll"_s, true},
            {u"naturalScroll"_s, false},
            {u"supportsLeftHanded"_s, !touchpad},
            {u"leftHanded"_s, false},
            {u"tapFingerCount"_s, touchpad ? 3 : 0},
            {u"tapToClick"_s, false}};
}

} // namespace

/// Keyboard layouts in KWin's file and pointer settings of KWin's objects.
class TestInput : public QObject
{
    Q_OBJECT

public:
    explicit TestInput(const QString &address)
        : m_bus(QDBusConnection::connectToBus(address, u"client"_s))
        , m_mockBus(QDBusConnection::connectToBus(address, u"kwin"_s))
    {
    }

public Q_SLOTS:
    void onReload() { ++m_reloads; }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_bus.isConnected());
        QVERIFY(m_mockBus.connect(QString(), u"/Layouts"_s, u"org.kde.keyboard"_s, u"reloadConfig"_s, this,
                                  SLOT(onReload())));
    }

    void init()
    {
        m_reloads = 0;
        QFile::remove(configPath());
    }

    void readsTheRules()
    {
        QBuffer file;
        file.setData("<?xml version='1.0'?><xkbConfigRegistry><layoutList>"
                     "<layout><configItem><name>de</name><shortDescription>de</shortDescription>"
                     "<description>German</description></configItem><variantList><variant><configItem>"
                     "<name>nodeadkeys</name><description>German (no dead keys)</description></configItem></variant>"
                     "</variantList></layout>"
                     "<layout><configItem><name>al</name><description>Albanian</description></configItem></layout>"
                     "<layout><configItem><name>custom</name><description>A user-defined custom Layout</description>"
                     "</configItem></layout></layoutList></xkbConfigRegistry>");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QList<KeyboardLayouts::NamedLayout> layouts = KeyboardLayouts::parseRules(file);
        QCOMPARE(layouts.size(), 3);
        QCOMPARE(layouts.at(0).name, u"Albanian"_s);
        QCOMPARE(layouts.at(2).layout.layout, u"de"_s);
        QCOMPARE(layouts.at(2).layout.variant, u"nodeadkeys"_s);
    }

    void knowsTheInstalledLayouts()
    {
        KeyboardLayouts layouts(m_bus, u"kxkbrc"_s, rules());
        layouts.load();
        QVERIFY(layouts.available().size() > 300);
        // Nothing is configured yet.
        QVERIFY(layouts.layouts().isEmpty());
    }

    void savesWhatKWinReads()
    {
        KeyboardLayouts layouts(m_bus, u"kxkbrc"_s, rules());
        layouts.load();
        layouts.add(u"us"_s);
        layouts.add(u"de|nodeadkeys"_s);
        layouts.add(u"de|nodeadkeys"_s);
        layouts.add(u"does not exist"_s);
        QCOMPARE(layouts.layouts().size(), 2);
        QCOMPARE(entry("LayoutList"), u"us,de"_s);
        QCOMPARE(entry("VariantList"), u",nodeadkeys"_s);
        QCOMPARE(entry("Use"), u"true"_s);
        QTRY_COMPARE(m_reloads, 2);

        layouts.move(1, 0);
        QCOMPARE(entry("LayoutList"), u"de,us"_s);
        layouts.remove(0);
        QCOMPARE(entry("LayoutList"), u"us"_s);
        QCOMPARE(entry("VariantList"), QString());
        // Without any layout nobody could type.
        layouts.remove(0);
        QCOMPARE(entry("LayoutList"), u"us"_s);

        KeyboardLayouts again(m_bus, u"kxkbrc"_s, rules());
        again.load();
        QCOMPARE(again.layouts().size(), 1);
        QCOMPARE(again.layouts().at(0).toMap().value(u"label"_s).toString(), u"English (US)"_s);
    }

    void keepsOtherKeyboardSettings()
    {
        {
            QFile file(configPath());
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[Layout]\nModel=pc105\nOptions=caps:escape\nResetOldOptions=true\nUse=true\n"
                       "LayoutList=us\nVariantList=\n\n[Other]\nkey=value\n");
        }
        KeyboardLayouts layouts(m_bus, u"kxkbrc"_s, rules());
        layouts.load();
        layouts.add(u"fr"_s);
        QCOMPARE(entry("LayoutList"), u"us,fr"_s);
        QCOMPARE(entry("Model"), u"pc105"_s);
        QCOMPARE(entry("Options"), u"caps:escape"_s);
        QCOMPARE(entry("ResetOldOptions"), u"true"_s);
        const KConfig config(u"kxkbrc"_s, KConfig::NoGlobals);
        QCOMPARE(config.group(u"Other"_s).readEntry("key", QString()), u"value"_s);
    }

    void holdsFourLayouts()
    {
        KeyboardLayouts layouts(m_bus, u"kxkbrc"_s, rules());
        layouts.load();
        for (const QString &name : {u"us"_s, u"de"_s, u"fr"_s, u"es"_s, u"it"_s}) {
            layouts.add(name);
        }
        QVERIFY(layouts.full());
        QCOMPARE(entry("LayoutList"), u"us,de,fr,es"_s);
    }

    void withoutKWin()
    {
        PointerDevices pointers(m_bus);
        QTest::qWait(100);
        QVERIFY(!pointers.ready());
        QVERIFY(pointers.mouse().isEmpty());
    }

    void changesEveryDeviceOfAKind()
    {
        MockObject kwin(m_mockBus, u"org.kde.KWin"_s, devicePath({}));
        kwin.properties[devicePath({})] = {
            {u"devicesSysNames"_s, QStringList{u"event1"_s, u"event2"_s, u"event3"_s, u"../bad"_s}}};
        kwin.properties[devicePath(u"event1"_s)] = device(u"Desk Mouse"_s, false);
        kwin.properties[devicePath(u"event2"_s)] = device(u"Travel Mouse"_s, false);
        kwin.properties[devicePath(u"event3"_s)] = device(u"Touchpad"_s, true);

        PointerDevices pointers(m_bus);
        QTRY_COMPARE(pointers.mouse().value(u"names"_s).toStringList().size(), 2);
        QTRY_COMPARE(pointers.touchpad().value(u"names"_s).toStringList(), QStringList{u"Touchpad"_s});
        QVERIFY(pointers.ready());

        pointers.set(false, u"pointerAcceleration"_s, 0.5);
        QTRY_COMPARE(pointers.mouse().value(u"pointerAcceleration"_s).toDouble(), 0.5);
        QTRY_COMPARE(kwin.calls.size(), 2);
        QCOMPARE(kwin.properties[devicePath(u"event2"_s)].value(u"pointerAcceleration"_s).toDouble(), 0.5);
        QCOMPARE(kwin.properties[devicePath(u"event3"_s)].value(u"pointerAcceleration"_s).toDouble(), 0.0);

        pointers.set(true, u"tapToClick"_s, true);
        QTRY_VERIFY(pointers.touchpad().value(u"tapToClick"_s).toBool());
        // A mouse cannot be tapped, and other properties are not for this page.
        pointers.set(false, u"tapToClick"_s, true);
        QTest::ignoreMessage(QtWarningMsg, "Refusing to set \"enabled\"");
        pointers.set(false, u"enabled"_s, false);
        QTest::qWait(50);
        QCOMPARE(kwin.calls.size(), 3);
    }

private:
    static QString configPath()
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kxkbrc"_s;
    }
    static QString rules() { return u"/usr/share/X11/xkb/rules/evdev.xml"_s; }
    static QString entry(const char *key)
    {
        const KConfig config(u"kxkbrc"_s, KConfig::NoGlobals);
        return config.group(u"Layout"_s).readEntry(key, QString());
    }

    QDBusConnection m_bus;
    QDBusConnection m_mockBus;
    int m_reloads = 0;
};

int main(int argc, char *argv[])
{
    const QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    const PrivateBus bus;
    const QCoreApplication app(argc, argv);
    TestInput test(bus.address());
    return QTest::qExec(&test, argc, argv);
}

#include "tst_input.moc"
