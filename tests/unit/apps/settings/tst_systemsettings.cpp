#include "hostsettings.h"
#include "localesettings.h"
#include "mockobject.h"
#include "mockservices.h"
#include "systeminformation.h"
#include "timesettings.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

/// Time, language and name of the computer against mocks of systemd's
/// services, and the facts on the About page.
class TestSystemSettings : public QObject
{
    Q_OBJECT

public:
    explicit TestSystemSettings(const QString &address)
        : m_bus(QDBusConnection::connectToBus(address, u"client"_s))
        , m_mockBus(QDBusConnection::connectToBus(address, u"systemd"_s))
    {
    }

private Q_SLOTS:
    void saysThatAServiceIsMissing()
    {
        const TimeSettings time(m_bus);
        QVERIFY(!time.unavailable());
        QTRY_VERIFY(time.unavailable());
        QVERIFY(!time.ready());
    }

    void changesTimeZoneAndClock()
    {
        const QString path = u"/org/freedesktop/timedate1"_s;
        MockObject mock(m_mockBus, u"org.freedesktop.timedate1"_s, path);
        mock.properties[path] = {
            {u"Timezone"_s, u"Europe/Berlin"_s}, {u"NTP"_s, true}, {u"CanNTP"_s, true}, {u"NTPSynchronized"_s, true}};
        mock.results[u"ListTimezones"_s] = QStringList{u"America/New_York"_s, u"America/Argentina/Salta"_s, u"UTC"_s};

        TimeSettings time(m_bus);
        QTRY_VERIFY(time.ready());
        QCOMPARE(time.timeZone(), u"Europe/Berlin"_s);
        QVERIFY(time.automatic() && time.canBeAutomatic() && time.synchronized());

        time.loadTimeZones();
        QTRY_COMPARE(time.timeZones().size(), 3);
        QCOMPARE(time.timeZones().at(0).toMap().value(u"label"_s).toString(), u"New York"_s);
        QVERIFY(time.timeZones().at(0).toMap().value(u"detail"_s).toString().startsWith(u"America · UTC-0"_s));
        QVERIFY(time.timeZones().at(1).toMap().value(u"detail"_s).toString().startsWith(u"America, Argentina · "_s));

        mock.calls.clear();
        time.setTimeZone(u"UTC"_s);
        QVERIFY(time.busy());
        QTRY_VERIFY(!time.busy());
        QCOMPARE(mock.calls.at(0).method, u"SetTimezone"_s);
        // The second value lets polkit ask for the password.
        QCOMPARE(mock.calls.at(0).arguments, (QVariantList{u"UTC"_s, true}));
        time.setAutomatic(false);
        QTRY_COMPARE(mock.calls.size(), 2);
        QCOMPARE(mock.calls.at(1).arguments, (QVariantList{false, true}));

        mock.change(path, u"org.freedesktop.timedate1"_s, {{u"Timezone"_s, u"UTC"_s}, {u"NTP"_s, false}});
        QTRY_COMPARE(time.timeZone(), u"UTC"_s);
        QTRY_VERIFY(!time.automatic());

        time.setClock(u"2026-12-24"_s, u"18:30"_s);
        QTRY_COMPARE(mock.calls.size(), 3);
        QCOMPARE(mock.calls.at(2).method, u"SetTime"_s);
        const QDateTime expected(QDate(2026, 12, 24), QTime(18, 30), QTimeZone::utc());
        QCOMPARE(mock.calls.at(2).arguments.at(0).toLongLong(), expected.toMSecsSinceEpoch() * 1000);

        const QSignalSpy failed(&time, &TimeSettings::failed);
        time.setClock(u"2026-02-31"_s, u"18:30"_s);
        time.setClock(u"2026-02-01"_s, u"25:00"_s);
        QCOMPARE(failed.count(), 2);
        QCOMPARE(mock.calls.size(), 3);
    }

    void explainsARefusal()
    {
        const QString path = u"/org/freedesktop/timedate1"_s;
        MockObject mock(m_mockBus, u"org.freedesktop.timedate1"_s, path);
        mock.properties[path] = {{u"Timezone"_s, u"UTC"_s}, {u"NTP"_s, false}};
        TimeSettings time(m_bus);
        QTRY_VERIFY(time.ready());
        const QSignalSpy failed(&time, &TimeSettings::failed);
        mock.nextError = u"org.freedesktop.DBus.Error.AccessDenied"_s;
        time.setAutomatic(true);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed.at(0).at(0).toString().contains(u"not authorized"_s));
        QVERIFY(!time.busy());
        QVERIFY(!time.automatic());
    }

    void changesLanguageAndFormats()
    {
        const QString path = u"/org/freedesktop/locale1"_s;
        MockObject mock(m_mockBus, u"org.freedesktop.locale1"_s, path);
        mock.properties[path] = {{u"Locale"_s, QStringList{u"LANG=en_US.UTF-8"_s, u"LANGUAGE=en_US"_s,
                                                           u"LC_MESSAGES=en_GB.UTF-8"_s, u"LC_COLLATE=C.UTF-8"_s}}};
        LocaleSettings locale(m_bus);
        QTRY_VERIFY(locale.ready());
        QCOMPARE(locale.language(), u"en_US.UTF-8"_s);
        QCOMPARE(locale.formats(), u"en_US.UTF-8"_s);

        locale.setLanguage(u"de_DE.UTF-8"_s);
        QTRY_COMPARE(mock.calls.size(), 1);
        QCOMPARE(mock.calls.at(0).method, u"SetLocale"_s);
        QCOMPARE(mock.calls.at(0).arguments.at(0).toStringList(),
                 (QStringList{u"LANG=de_DE.UTF-8"_s, u"LC_COLLATE=C.UTF-8"_s}));
        QCOMPARE(mock.calls.at(0).arguments.at(1).toBool(), true);

        locale.setFormats(u"de_AT.UTF-8"_s);
        QTRY_COMPARE(mock.calls.size(), 2);
        const QStringList assignments = mock.calls.at(1).arguments.at(0).toStringList();
        QVERIFY(assignments.contains(u"LANG=en_US.UTF-8"_s));
        QVERIFY(assignments.contains(u"LC_COLLATE=C.UTF-8"_s));
        QVERIFY(assignments.contains(u"LC_TIME=de_AT.UTF-8"_s));
        QVERIFY(assignments.contains(u"LC_MONETARY=de_AT.UTF-8"_s));

        // The same formats as the language need no settings of their own.
        mock.change(path, u"org.freedesktop.locale1"_s, {{u"Locale"_s, assignments}});
        QTRY_COMPARE(locale.formats(), u"de_AT.UTF-8"_s);
        locale.setFormats(u"en_US.UTF-8"_s);
        QTRY_COMPARE(mock.calls.size(), 3);
        QCOMPARE(mock.calls.at(2).arguments.at(0).toStringList().filter(u"LC_TIME"_s).size(), 0);

        locale.setLanguage(u"en_US.UTF-8 LD_PRELOAD=x"_s);
        QTest::qWait(50);
        QCOMPARE(mock.calls.size(), 3);
    }

    void listsLocales()
    {
        QCOMPARE(LocaleSettings::parseLocales("C\nC.utf8\nPOSIX\nde_DE.utf8\nde_DE.utf8\nde_DE.iso88591\n"
                                              "sr_RS.utf8@latin\n"),
                 (QStringList{u"de_DE.UTF-8"_s, u"sr_RS.UTF-8@latin"_s}));
        QCOMPARE(LocaleSettings::describe(u"de_AT.UTF-8"_s), u"German (Austria)"_s);
        QCOMPARE(LocaleSettings::describe(u"xx_XX.UTF-8"_s), u"xx_XX.UTF-8"_s);
        QVERIFY(LocaleSettings::example(u"de_DE.UTF-8"_s).contains(u"1.234,50"_s));
    }

    void renamesTheComputer()
    {
        const QString path = u"/org/freedesktop/hostname1"_s;
        MockObject mock(m_mockBus, u"org.freedesktop.hostname1"_s, path);
        mock.properties[path] = {{u"StaticHostname"_s, u"desk"_s}, {u"Hostname"_s, u"desk"_s}};
        HostSettings host(m_bus);
        QTRY_COMPARE(host.name(), u"desk"_s);
        const QSignalSpy failed(&host, &HostSettings::failed);
        host.setName(u"not a name"_s);
        QCOMPARE(failed.count(), 1);
        host.setName(u"laptop-2"_s);
        QTRY_COMPARE(mock.calls.size(), 1);
        QCOMPARE(mock.calls.at(0).method, u"SetStaticHostname"_s);
        QCOMPARE(mock.calls.at(0).arguments, (QVariantList{u"laptop-2"_s, true}));
    }

    void checksNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("valid");
        QTest::newRow("simple") << u"nexus"_s << true;
        QTest::newRow("one letter") << u"n"_s << true;
        QTest::newRow("hyphen") << u"my-pc-2"_s << true;
        QTest::newRow("longest") << QString(63, u'a') << true;
        QTest::newRow("empty") << QString() << false;
        QTest::newRow("too long") << QString(64, u'a') << false;
        QTest::newRow("hyphen at the start") << u"-pc"_s << false;
        QTest::newRow("hyphen at the end") << u"pc-"_s << false;
        QTest::newRow("line break") << u"pc\n"_s << false;
        QTest::newRow("space") << u"my pc"_s << false;
        QTest::newRow("umlaut") << u"büro"_s << false;
    }

    void checksNames()
    {
        QFETCH(const QString, name);
        QTEST(HostSettings::isValidName(name), "valid");
    }

    void readsSystemInformation()
    {
        const QTemporaryDir root;
        QDir(root.path()).mkpath(u"etc"_s);
        QDir(root.path()).mkpath(u"proc"_s);
        write(root.filePath(u"etc/os-release"_s),
              "NAME=\"NEXUS OS\"\nID=nexus\nID_LIKE=\"ubuntu debian\"\nVERSION='0.1'\nUBUNTU_CODENAME=resolute\n");
        write(root.filePath(u"proc/cpuinfo"_s), "processor\t: 0\nmodel name\t: Example  CPU 9\n");
        write(root.filePath(u"proc/meminfo"_s), "MemTotal:       16777216 kB\n");
        const SystemInformation system(root.path());
        QCOMPARE(system.version(), u"0.1"_s);
        QCOMPARE(system.base(), u"Ubuntu, resolute"_s);
        QCOMPARE(system.processor(), u"Example CPU 9"_s);
        QCOMPARE(system.memory(), u"16.0 GB"_s);
        QVERIFY(system.license().isEmpty());

        const SystemInformation empty(root.filePath(u"missing"_s));
        QCOMPARE(empty.memory(), QString());
        QCOMPARE(empty.base(), QString());
    }

private:
    static void write(const QString &path, const QByteArray &data)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

    QDBusConnection m_bus;
    QDBusConnection m_mockBus;
};

int main(int argc, char *argv[])
{
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    const PrivateBus bus;
    const QCoreApplication app(argc, argv);
    TestSystemSettings test(bus.address());
    return QTest::qExec(&test, argc, argv);
}

#include "tst_systemsettings.moc"
