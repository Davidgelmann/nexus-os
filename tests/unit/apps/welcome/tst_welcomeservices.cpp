#include "welcometest.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{

QString objectPath(const QString &service)
{
    return u"/io/github/davidgelmann/Nexus1/"_s + service;
}

void announce(const QString &service, const QVariantMap &changed)
{
    QDBusMessage message =
        QDBusMessage::createSignal(objectPath(service), u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    message << u"io.github.davidgelmann.Nexus1."_s + service << changed << QStringList();
    QDBusConnection::sessionBus().send(message);
}

} // namespace

/// The properties of the contract that Welcome reads.
class MockNetwork : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.Nexus1.Network")
    Q_PROPERTY(bool Available MEMBER available)
    Q_PROPERTY(QString State MEMBER state)
    Q_PROPERTY(QString Connectivity MEMBER connectivity)
    Q_PROPERTY(QString PrimaryType MEMBER primaryType)
    Q_PROPERTY(QString PrimaryName MEMBER primaryName)
    Q_PROPERTY(uchar PrimaryStrength MEMBER primaryStrength)
    Q_PROPERTY(bool NetworkingEnabled MEMBER networkingEnabled)
    Q_PROPERTY(bool WifiAvailable MEMBER wifiAvailable)

public:
    using QObject::QObject;

    void change(const QVariantMap &values)
    {
        for (const auto &[name, value] : values.asKeyValueRange()) {
            setProperty(name.toLatin1().constData(), value);
        }
        announce(u"Network"_s, values);
    }

    bool available = true;
    QString state = u"disconnected"_s;
    QString connectivity = u"none"_s;
    QString primaryType;
    QString primaryName;
    uchar primaryStrength = 0;
    bool networkingEnabled = true;
    bool wifiAvailable = true;
};

class MockFlatpak : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.Nexus1.Flatpak")
    Q_PROPERTY(bool Available MEMBER available)
    Q_PROPERTY(QList<QVariantMap> Remotes MEMBER remotes)

public:
    using QObject::QObject;

    void addFlathub()
    {
        remotes = {{{u"name"_s, u"flathub"_s},
                    {u"title"_s, u"Flathub"_s},
                    {u"url"_s, u"https://dl.flathub.org/repo/"_s},
                    {u"enabled"_s, true}}};
        announce(u"Flatpak"_s, {{u"Remotes"_s, QVariant::fromValue(remotes)}});
    }

    bool available = true;
    QList<QVariantMap> remotes;
    int calls = 0;
    QString answer; // Last part of an error name, or empty for success.

public Q_SLOTS:
    void EnableFlathub() // NOLINT(readability-identifier-naming)
    {
        ++calls;
        if (!answer.isEmpty()) {
            sendErrorReply(u"io.github.davidgelmann.Nexus1.Error."_s + answer, u"Details for the log"_s);
        }
    }
};

/// The steps that talk to the NEXUS services, against objects on a private bus.
class TestWelcomeServices : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<welcometest::Environment> m_environment;
    std::unique_ptr<MockNetwork> m_network;
    std::unique_ptr<MockFlatpak> m_flatpak;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

    [[nodiscard]] QQuickItem *item(const char *name) const
    {
        return apptest::findByName(m_window, QString::fromLatin1(name));
    }
    [[nodiscard]] QString title(const char *name) const { return item(name)->property("title").toString(); }

    [[nodiscard]] bool load(int step)
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_window = apptest::loadWindow(*m_engine, "Nexus.Welcome");
        return m_window != nullptr && welcometest::goTo(m_window, step);
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_environment = std::make_unique<welcometest::Environment>();
        qDBusRegisterMetaType<QList<QVariantMap>>();
        QVERIFY(m_environment->ready());

        // Stands in for Settings and writes down its arguments.
        QVERIFY(QDir().mkpath(m_environment->path(u"bin"_s)));
        QVERIFY(
            m_environment->write(u"bin/nexus-settings"_s, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$HOME/arguments\"\n"));
        QVERIFY(QFile::setPermissions(m_environment->path(u"bin/nexus-settings"_s),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", (m_environment->path(u"bin"_s) + u':' + qEnvironmentVariable("PATH")).toUtf8());
        QVERIFY(m_environment->install(u"io.github.davidgelmann.NexusStore"_s));
    }

    void init()
    {
        m_network = std::make_unique<MockNetwork>();
        m_flatpak = std::make_unique<MockFlatpak>();
        QDBusConnection bus = QDBusConnection::sessionBus();
        constexpr auto options = QDBusConnection::ExportAllContents;
        QVERIFY(bus.registerObject(objectPath(u"Network"_s), m_network.get(), options));
        QVERIFY(bus.registerObject(objectPath(u"Flatpak"_s), m_flatpak.get(), options));
        QVERIFY(bus.registerService(u"io.github.davidgelmann.Nexus1"_s));
    }

    void cleanup()
    {
        m_engine.reset();
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterService(u"io.github.davidgelmann.Nexus1"_s);
        bus.unregisterObject(objectPath(u"Network"_s));
        bus.unregisterObject(objectPath(u"Flatpak"_s));
    }

    void networkStateIsFollowed()
    {
        QVERIFY(load(2));
        QTRY_COMPARE(title("networkState"), u"Not connected"_s);
        QVERIFY(item("networkSettings") != nullptr);
        QVERIFY(welcometest::savePicture(m_window, u"connect-offline-light"_s));

        m_network->change({{u"State"_s, u"connecting"_s}});
        QTRY_COMPARE(title("networkState"), u"Connecting"_s);
        QVERIFY(welcometest::savePicture(m_window, u"connect-connecting-light"_s));

        m_network->change({{u"State"_s, u"connected"_s},
                           {u"Connectivity"_s, u"portal"_s},
                           {u"PrimaryType"_s, u"wifi"_s},
                           {u"PrimaryName"_s, u"Test network"_s},
                           {u"PrimaryStrength"_s, QVariant::fromValue(uchar(80))}});
        QTRY_COMPARE(title("networkState"), u"Sign-in needed"_s);
        QVERIFY(item("networkSettings") != nullptr);

        m_network->change({{u"Connectivity"_s, u"full"_s}});
        QTRY_COMPARE(title("networkState"), u"You are connected"_s);
        QCOMPARE(item("networkState")->property("text").toString(), u"Test network"_s);
        QCOMPARE(item("networkState")->property("symbol").toString(), u"network-wireless-connected-75-symbolic"_s);
        QVERIFY(item("networkSettings") == nullptr);
        QVERIFY(welcometest::savePicture(m_window, u"connect-online-light"_s));

        m_network->change({{u"NetworkingEnabled"_s, false}, {u"State"_s, u"asleep"_s}});
        QTRY_COMPARE(title("networkState"), u"Networking is off"_s);
        m_network->change({{u"Available"_s, false}});
        QTRY_COMPARE(title("networkState"), u"Networking is not available"_s);
        QVERIFY(item("networkSettings") == nullptr);
    }

    void networkSettingsOpenOnTheRightPage()
    {
        QVERIFY(load(2));
        QTRY_VERIFY(item("networkSettings") != nullptr);
        apptest::click(item("networkSettings"));
        QTRY_COMPARE(m_environment->read(u"arguments"_s), QByteArray("--page\nnetwork\n"));
    }

    void flathubIsTurnedOnOnlyOnRequest()
    {
        QVERIFY(load(3));
        QTRY_COMPARE(title("flathubState"), u"Flathub is off"_s);
        QCOMPARE(m_flatpak->calls, 0);
        QVERIFY(welcometest::savePicture(m_window, u"flathub-off-light"_s));

        // The person closes the password dialog.
        m_flatpak->answer = u"NotAuthorized"_s;
        apptest::click(item("enableFlathub"));
        QTRY_VERIFY(item("flathubProblem") != nullptr);
        QVERIFY(item("flathubProblem")->property("text").toString().contains(u"permission was not given"_s));
        QCOMPARE(title("flathubState"), u"Flathub is off"_s);
        QCOMPARE(m_flatpak->calls, 1);
        QVERIFY(welcometest::savePicture(m_window, u"flathub-refused-light"_s));

        m_flatpak->answer.clear();
        apptest::click(item("enableFlathub"));
        QTRY_COMPARE(title("flathubState"), u"Flathub is on"_s);
        QCOMPARE(m_flatpak->calls, 2);
        QVERIFY(item("flathubProblem") == nullptr);
        QVERIFY(item("enableFlathub") == nullptr);
        QVERIFY(item("openStore") != nullptr);
        QVERIFY(welcometest::savePicture(m_window, u"flathub-on-light"_s));
    }

    void flathubThatIsAlreadyOnIsShown()
    {
        QVERIFY(load(3));
        QTRY_COMPARE(title("flathubState"), u"Flathub is off"_s);
        m_flatpak->addFlathub();
        QTRY_COMPARE(title("flathubState"), u"Flathub is on"_s);
        QVERIFY(item("enableFlathub") == nullptr);
    }

    void serviceThatStopsIsReported()
    {
        QVERIFY(load(3));
        QTRY_VERIFY(item("enableFlathub") != nullptr);
        QDBusConnection::sessionBus().unregisterService(u"io.github.davidgelmann.Nexus1"_s);
        QTRY_COMPARE(title("flathubState"), u"Flathub cannot be set up now"_s);
        QVERIFY(item("enableFlathub") == nullptr);
    }
};

QTEST_MAIN(TestWelcomeServices)
#include "tst_welcomeservices.moc"
