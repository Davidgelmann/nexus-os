// Runs on a private bus that starts nexus-system-mock; see CMakeLists.txt.
#include "dbusvalues.h"
#include "interfacedescription.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

namespace
{
const QString sessionName = QStringLiteral("io.github.davidgelmann.Nexus1");
const QString recoveryName = QStringLiteral("io.github.davidgelmann.NexusRecovery1");
// NexusJob waits three seconds before it gives up an unknown job.
constexpr int jobTimeout = 10000;
} // namespace

class TestNexusSystem : public QObject
{
    Q_OBJECT

private:
    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;

    // Creates `body` inside an object with the ID root and a log array.
    void create(const QString &body)
    {
        QQmlComponent component(&m_engine);
        component.setData(QStringLiteral("import QtQml\nimport QtQuick.Templates as T\nimport Nexus.System\n"
                                         "QtObject { id: root; property var log: []\n%1\n}")
                              .arg(body)
                              .toUtf8(),
                          QUrl(QStringLiteral("test.qml")));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString()));
    }

    // The result of a JavaScript expression as JSON text.
    [[nodiscard]] QString js(const QString &expression) const
    {
        QQmlExpression code(qmlContext(m_root.get()), m_root.get(),
                            QStringLiteral("JSON.stringify(%1)").arg(expression));
        const QVariant result = code.evaluate();
        return code.hasError() ? code.error().toString() : result.toString();
    }

    void run(const QString &statement) const
    {
        QQmlExpression code(qmlContext(m_root.get()), m_root.get(), statement);
        code.evaluate();
        QVERIFY2(!code.hasError(), qPrintable(code.error().toString()));
    }

    static QVariantList mock(const QString &method, const QVariantList &arguments = {},
                             const QString &name = sessionName)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(name, QStringLiteral("/mock"),
                                                              QStringLiteral("io.github.davidgelmann.Mock"), method);
        message.setArguments(arguments);
        return QDBusConnection::sessionBus().call(message).arguments();
    }

    static bool runs(const QString &name)
    {
        return QDBusConnection::sessionBus().interface()->isServiceRegistered(name).value();
    }

    static void stopMock(const QString &name)
    {
        if (runs(name)) {
            mock(QStringLiteral("Crash"), {}, name);
            QTRY_VERIFY(!runs(name));
        }
    }

    void createReady(const QString &service, const QString &more = {})
    {
        create(
            QStringLiteral("property NexusService s: NexusService { id: s; service: \"%1\" }\n%2").arg(service, more));
        QTRY_COMPARE(js(QStringLiteral("s.ready")), QStringLiteral("true"));
    }

    static bool loadIsHeld() { return mock(QStringLiteral("IsLoadHeld")).value(0).toBool(); }

private Q_SLOTS:
    // Qt holds signals back, but not replies, until a new connection has seen
    // the event loop once. The tests about their order start after that.
    void initTestCase()
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        const QSignalSpy registered(bus.interface(), &QDBusConnectionInterface::serviceRegistered);
        QVERIFY(bus.registerService(QStringLiteral("io.github.davidgelmann.Test")));
        QTRY_VERIFY(!registered.isEmpty());
    }

    void cleanup()
    {
        m_root.reset();
        stopMock(sessionName);
        stopMock(recoveryName);
    }

    void everyInterfaceIsUsable()
    {
        const QStringList services = InterfaceDescription::services();
        QCOMPARE(services, QStringList({QStringLiteral("Audio"), QStringLiteral("Bluetooth"), QStringLiteral("Flatpak"),
                                        QStringLiteral("Gaming"), QStringLiteral("Hardware"), QStringLiteral("Network"),
                                        QStringLiteral("Power"), QStringLiteral("Updates"), QStringLiteral("Recovery")}));
        for (const QString &service : services) {
            const auto description = InterfaceDescription::load(service);
            QVERIFY2(description.isValid(), qPrintable(service));
            QVERIFY(!description.properties.isEmpty());
            QVERIFY(!description.methods.isEmpty());
            QCOMPARE(description.systemBus, service == u"Recovery");
            // Every value that a client can send has a supported type.
            const auto supported = [](const QString &type) {
                return DBusValues::toDBus(DBusValues::defaultFor(type), type).has_value();
            };
            for (const auto &method : description.methods) {
                for (const QString &type : method.inputTypes) {
                    QVERIFY2(supported(type), qPrintable(service + u' ' + type));
                }
            }
            for (const auto &property : description.properties) {
                QVERIFY2(!property.writable || supported(property.type), qPrintable(service + u' ' + property.type));
            }
        }
        QVERIFY(!InterfaceDescription::load(QStringLiteral("Nothing")).isValid());
    }

    void numbersMustFit_data()
    {
        QTest::addColumn<QVariant>("value");
        QTest::addColumn<QString>("type");
        QTest::addColumn<QVariant>("expected");
        QTest::newRow("byte") << QVariant(200) << "y" << QVariant::fromValue<uchar>(200);
        QTest::newRow("byte too large") << QVariant(256) << "y" << QVariant();
        QTest::newRow("negative") << QVariant(-1) << "u" << QVariant();
        QTest::newRow("whole double") << QVariant(7.0) << "u" << QVariant::fromValue<uint>(7);
        QTest::newRow("fraction") << QVariant(7.5) << "u" << QVariant();
        QTest::newRow("not a number") << QVariant(qQNaN()) << "d" << QVariant();
        QTest::newRow("integer as double") << QVariant(1) << "d" << QVariant(1.0);
        QTest::newRow("int64") << QVariant(-5e9) << "x" << QVariant::fromValue<qlonglong>(-5000000000);
        QTest::newRow("uint64") << QVariant(5e9) << "t" << QVariant::fromValue<qulonglong>(5000000000);
        QTest::newRow("beyond exact") << QVariant(1e19) << "t" << QVariant();
        QTest::newRow("text for number") << QVariant(QStringLiteral("7")) << "u" << QVariant();
        QTest::newRow("number for text") << QVariant(7) << "s" << QVariant();
        QTest::newRow("number for boolean") << QVariant(1) << "b" << QVariant();
    }

    void numbersMustFit()
    {
        QFETCH(QVariant, value);
        QFETCH(QString, type);
        QFETCH(QVariant, expected);
        const std::optional<QVariant> result = DBusValues::toDBus(value, type);
        QCOMPARE(result.has_value(), expected.isValid());
        if (result) {
            QCOMPARE(result->metaType(), expected.metaType());
            QCOMPARE(*result, expected);
        }
    }

    void startsServiceAndLoads()
    {
        QVERIFY(!runs(sessionName));
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Network\" }\n"
                              "property int count: s.values.AccessPoints.length\n"
                              "property string state: s.values.State"));
        // Usable at once, with empty values.
        QCOMPARE(js(QStringLiteral("[s.ready, count, state, s.values.PrimaryStrength, s.values.WifiEnabled]")),
                 QStringLiteral("[false,0,\"\",0,false]"));
        QTRY_COMPARE(js(QStringLiteral("s.ready")), QStringLiteral("true"));
        QCOMPARE(js(QStringLiteral("[count, state]")), QStringLiteral("[1,\"connected\"]"));
        // Typos and additions outside the contract do not appear.
        QCOMPARE(js(QStringLiteral("s.values.NotInTheContract === undefined")), QStringLiteral("true"));
    }

    void valuesArePlain()
    {
        createReady(QStringLiteral("Network"));
        QCOMPARE(js(QStringLiteral("s.values.AccessPoints")),
                 QStringLiteral("[{\"active\":true,\"frequency\":5180,\"ssid\":\"Home\",\"strength\":70}]"));
        QCOMPARE(
            js(QStringLiteral("s.values.Devices")),
            QStringLiteral("[{\"addresses\":[\"10.0.0.2\",\"fe80::1\"],\"name\":\"eth0\",\"nested\":[{\"deep\":1}]}]"));
        QCOMPARE(
            js(QStringLiteral("[Array.isArray(s.values.AccessPoints), Array.isArray(s.values.Devices[0].addresses),"
                              "typeof s.values.PrimaryStrength, typeof s.values.AccessPoints[0].frequency,"
                              "s.values.AccessPoints.filter(a => a.active).map(a => a.ssid)]")),
            QStringLiteral("[true,true,\"number\",\"number\",[\"Home\"]]"));

        createReady(QStringLiteral("Hardware"));
        QCOMPARE(js(QStringLiteral("s.values.Summary")),
                 QStringLiteral("{\"hostname\":\"nexus\",\"memoryBytes\":68719476736}"));
        createReady(QStringLiteral("Power"));
        QCOMPARE(js(QStringLiteral("[s.values.SecondsToEmpty, s.values.Profiles, s.values.Brightness]")),
                 QStringLiteral("[5000000000,[\"balanced\",\"performance\"],0.5]"));
    }

    void listsFollowChanges()
    {
        createReady(QStringLiteral("Network"), QStringLiteral("property int changes: 0\n"
                                                              "property var points: s.values.AccessPoints\n"
                                                              "onPointsChanged: ++changes"));
        const QString changes = js(QStringLiteral("changes"));
        mock(QStringLiteral("SetAccessPoints"), {QStringList{QStringLiteral("A"), QStringLiteral("B")}});
        QTRY_COMPARE(js(QStringLiteral("points")), QStringLiteral("[{\"ssid\":\"A\"},{\"ssid\":\"B\"}]"));
        const QString after = js(QStringLiteral("changes"));
        QVERIFY(after != changes);
        // The same list again does not disturb views.
        mock(QStringLiteral("SetAccessPoints"), {QStringList{QStringLiteral("A"), QStringLiteral("B")}});
        mock(QStringLiteral("Invalidate"));
        QTRY_COMPARE(js(QStringLiteral("s.values.State")), QStringLiteral("\"asleep\""));
        QCOMPARE(js(QStringLiteral("changes")), after);
    }

    void setChangesProperty()
    {
        createReady(QStringLiteral("Network"), QStringLiteral("property bool wifi: s.values.WifiEnabled"));
        run(QStringLiteral("s.set(\"WifiEnabled\", false, error => log.push(error))"));
        QTRY_COMPARE(js(QStringLiteral("[log, wifi]")), QStringLiteral("[[null],false]"));
        QCOMPARE(mock(QStringLiteral("LastCall")), QVariantList({QStringLiteral("WifiEnabled=b"), true}));

        createReady(QStringLiteral("Power"));
        run(QStringLiteral("s.set(\"Brightness\", 1)"));
        QTRY_COMPARE(js(QStringLiteral("s.values.Brightness")), QStringLiteral("1"));
        QCOMPARE(mock(QStringLiteral("LastCall")).value(0).toString(), QStringLiteral("Brightness=d"));
    }

    void refusedSetRestoresControl()
    {
        createReady(
            QStringLiteral("Network"),
            QStringLiteral("property T.Switch control: T.Switch { id: control\n"
                           "checked: s.values.NetworkingEnabled\n"
                           "onToggled: s.set(\"NetworkingEnabled\", checked, error => root.log.push(error)) }"));
        // What a click does. The property keeps its value, the control does not.
        run(QStringLiteral("control.toggle(); control.toggled()"));
        QCOMPARE(js(QStringLiteral("control.checked")), QStringLiteral("false"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[{\"name\":\"NotAuthorized\",\"message\":\"No\"}]"));
        QCOMPARE(js(QStringLiteral("control.checked")), QStringLiteral("true"));
    }

    // The service accepts the value and keeps the old one.
    void setWithoutEffectRestoresControl()
    {
        createReady(QStringLiteral("Power"),
                    QStringLiteral("property T.Switch control: T.Switch { id: control\n"
                                   "checked: s.values.Profile === \"performance\"\n"
                                   "onToggled: s.set(\"Profile\", \"performance\", error => root.log.push(error)) }"));
        run(QStringLiteral("control.toggle(); control.toggled()"));
        QCOMPARE(js(QStringLiteral("control.checked")), QStringLiteral("true"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[null]"));
        QCOMPARE(js(QStringLiteral("control.checked")), QStringLiteral("false"));
    }

    void valuesAreReadOnly()
    {
        createReady(QStringLiteral("Network"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("WifiEnabled is read-only")));
        run(QStringLiteral("s.values.WifiEnabled = false"));
        QCOMPARE(js(QStringLiteral("s.values.WifiEnabled")), QStringLiteral("true"));
    }

    void invalidatedPropertyIsReadAgain()
    {
        createReady(QStringLiteral("Network"));
        mock(QStringLiteral("Invalidate"));
        QTRY_COMPARE(js(QStringLiteral("s.values.State")), QStringLiteral("\"asleep\""));
    }

    // The answer to GetAll was written before the change, but arrives after it.
    void changeDuringTheFirstLoadWins()
    {
        mock(QStringLiteral("HoldNextLoad"));
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Network\" }"));
        QTRY_VERIFY(loadIsHeld());
        mock(QStringLiteral("SetState"), {QStringLiteral("roaming")});
        mock(QStringLiteral("ReleaseLoad"));
        QTRY_COMPARE(js(QStringLiteral("s.ready")), QStringLiteral("true"));
        QCOMPARE(js(QStringLiteral("s.values.State")), QStringLiteral("\"roaming\""));
        QCOMPARE(js(QStringLiteral("s.values.PrimaryStrength")), QStringLiteral("70"));
    }

    void changeDuringAReloadWins()
    {
        createReady(QStringLiteral("Network"));
        mock(QStringLiteral("HoldNextLoad"));
        mock(QStringLiteral("Invalidate"));
        QTRY_VERIFY(loadIsHeld());
        mock(QStringLiteral("SetState"), {QStringLiteral("roaming")});
        // Known values are not held back by the reload.
        QTRY_COMPARE(js(QStringLiteral("s.values.State")), QStringLiteral("\"roaming\""));
        mock(QStringLiteral("ReleaseLoad"));
        // This arrives after the held answer.
        mock(QStringLiteral("SetAccessPoints"), {QStringList{QStringLiteral("A")}});
        QTRY_COMPARE(js(QStringLiteral("s.values.AccessPoints")), QStringLiteral("[{\"ssid\":\"A\"}]"));
        QCOMPARE(js(QStringLiteral("s.values.State")), QStringLiteral("\"roaming\""));
    }

    void invalidationDuringALoadReadsAgain()
    {
        mock(QStringLiteral("HoldNextLoad"));
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Network\" }"));
        QTRY_VERIFY(loadIsHeld());
        mock(QStringLiteral("Invalidate"));
        mock(QStringLiteral("ReleaseLoad"));
        QTRY_COMPARE(js(QStringLiteral("[s.ready, s.values.State]")), QStringLiteral("[true,\"asleep\"]"));
    }

    void callConvertsArguments_data()
    {
        QTest::addColumn<QString>("service");
        QTest::addColumn<QString>("call");
        QTest::addColumn<QString>("received");
        QTest::addColumn<QString>("result");
        QTest::newRow("numbers") << "Audio" << "\"SetVolume\", [\"output\", 5, 1]" << "SetVolume(sud)" << "[null,null]";
        QTest::newRow("empty list") << "Flatpak" << "\"Update\", [[]]" << "Update(as)" << "[null,null]";
        QTest::newRow("strings") << "Flatpak" << "\"Update\", [[\"a\", \"b\"]]" << "Update(as)" << "[null,null]";
        QTest::newRow("no arguments") << "Network" << "\"ScanWifi\", []" << "ScanWifi()" << "[null,null]";
        QTest::newRow("result") << "Flatpak" << "\"Search\", [\"gimp\", 10]" << "Search(su)"
                                << "[null,[{\"id\":\"gimp\",\"installed\":false}]]";
    }

    void callConvertsArguments()
    {
        QFETCH(QString, service);
        QFETCH(QString, call);
        QFETCH(QString, received);
        QFETCH(QString, result);
        createReady(service);
        run(QStringLiteral("s.call(%1, (error, result) => log.push([error, result]))").arg(call));
        QTRY_COMPARE(js(QStringLiteral("log")), u'[' + result + u']');
        QCOMPARE(mock(QStringLiteral("LastCall")), QVariantList({received, true}));
    }

    void callReportsError()
    {
        createReady(QStringLiteral("Network"));
        run(QStringLiteral("s.call(\"ActivateConnection\", [\"Busy\"], (error, result) => log.push(error, result))"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[{\"name\":\"Busy\",\"message\":\"As asked\"},null]"));
        // Without a callback the failure is at least in the log.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("ActivateConnection.*Error.Busy")));
        const QSignalSpy warnings(&m_engine, &QQmlEngine::warnings);
        run(QStringLiteral("s.call(\"ActivateConnection\", [\"Busy\"])"));
        QTRY_VERIFY(!warnings.isEmpty());
    }

    void mistakesAreReported_data()
    {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("message");
        QTest::newRow("method") << "s.call(\"Fly\", [], done)" << "Network has no method \"Fly\"";
        QTest::newRow("property") << "s.set(\"Fly\", 1, done)" << "Network has no property \"Fly\"";
        QTest::newRow("read-only") << "s.set(\"State\", \"x\", done)" << "The property is read-only";
        QTest::newRow("count") << "s.call(\"ConnectWifi\", [\"a\"], done)" << "Needs 3 arguments, got 1";
        QTest::newRow("type") << "s.call(\"ConnectWifi\", [\"a\", 5, true], done)"
                              << "Argument \"password\" does not fit the D-Bus type \"s\"";
        QTest::newRow("no array") << "s.call(\"ActivateConnection\", \"a\", done)" << "The arguments must be an array";
        QTest::newRow("value") << "s.set(\"WifiEnabled\", 1, done)" << "The value does not fit the D-Bus type \"b\"";
    }

    void mistakesAreReported()
    {
        QFETCH(QString, code);
        QFETCH(QString, message);
        createReady(QStringLiteral("Network"), QStringLiteral("function done(error) { log.push(error) }"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QRegularExpression::escape(message)));
        run(code);
        // Callbacks never run inside the call.
        QCOMPARE(js(QStringLiteral("log.length")), QStringLiteral("0"));
        QTRY_COMPARE(js(QStringLiteral("log.length")), QStringLiteral("1"));
        QCOMPARE(js(QStringLiteral("log[0].name")), QStringLiteral("\"InvalidArgument\""));
        QCOMPARE(js(QStringLiteral("log[0].message === '%1'").arg(message)), QStringLiteral("true"));
    }

    void unknownServiceIsReported()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Unknown service \"Weather\"")));
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Weather\" }"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("There is no service \"Weather\"")));
        run(QStringLiteral("s.call(\"Refresh\", [], error => log.push(error.name))"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[\"InvalidArgument\"]"));
    }

    void slowCallDoesNotBlock()
    {
        createReady(QStringLiteral("Network"));
        QElapsedTimer timer;
        timer.start();
        run(QStringLiteral("s.call(\"ConnectWifi\", [\"slow\", \"\", false], error => log.push(error))"));
        QVERIFY(timer.elapsed() < 1000);
        // Other work goes on meanwhile.
        run(QStringLiteral("s.set(\"WifiEnabled\", false)"));
        QTRY_COMPARE(js(QStringLiteral("s.values.WifiEnabled")), QStringLiteral("false"));
        QCOMPARE(js(QStringLiteral("log.length")), QStringLiteral("0"));
        // Longer than the usual 25 seconds of D-Bus. Slow, so only on request.
        if (qEnvironmentVariableIsSet("NEXUS_SLOW_TESTS")) {
            QTest::qWait(27000);
            QCOMPARE(js(QStringLiteral("log.length")), QStringLiteral("0"));
        }
        mock(QStringLiteral("ReplySlow"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[null]"));
    }

    void recoversFromRestart()
    {
        createReady(QStringLiteral("Network"), QStringLiteral("property string state: s.values.State"));
        run(QStringLiteral("s.call(\"ConnectWifi\", [\"slow\", \"\", false], error => log.push(error.name))"));
        QTRY_COMPARE(mock(QStringLiteral("LastCall")).value(0).toString(), QStringLiteral("ConnectWifi(ssb)"));
        stopMock(sessionName);
        QTRY_COMPARE(js(QStringLiteral("[s.ready, state, s.values.AccessPoints, log]")),
                     QStringLiteral("[false,\"\",[],[\"NotAvailable\"]]"));
        // Anything that starts the service again is enough, here another program.
        mock(QStringLiteral("LastCall"));
        QTRY_COMPARE(js(QStringLiteral("[s.ready, state]")), QStringLiteral("[true,\"connected\"]"));
        // Changes arrive from the new process as well.
        run(QStringLiteral("s.set(\"WifiEnabled\", false)"));
        QTRY_COMPARE(js(QStringLiteral("s.values.WifiEnabled")), QStringLiteral("false"));
    }

    void otherSendersAreIgnored()
    {
        createReady(QStringLiteral("Updates"),
                    QStringLiteral("property Connections c: Connections { target: s\n"
                                   "function onNotified(name, args) { root.log.push([name, args]) } }"));
        const QString interface = sessionName + QStringLiteral(".Updates");
        QDBusMessage fake = QDBusMessage::createSignal(QStringLiteral("/io/github/davidgelmann/Nexus1/Updates"),
                                                       interface, QStringLiteral("JobProgress"));
        fake << QStringLiteral("fake") << 0.1 << QString();
        // Through its own connection, or the bus would not be involved.
        QDBusConnection other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("other"));
        QVERIFY(other.send(fake));
        // The bus has passed the signal on when it answers this.
        QVERIFY(other.interface()->isServiceRegistered(sessionName).value());
        QDBusConnection::disconnectFromBus(QStringLiteral("other"));
        mock(QStringLiteral("Progress"), {QStringLiteral("real"), 0.5, QStringLiteral("Stage")});
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[[\"JobProgress\",[\"real\",0.5,\"Stage\"]]]"));
    }

    void jobThatEndsBeforeTheReply()
    {
        createReady(QStringLiteral("Updates"), jobCode);
        run(QStringLiteral("s.call(\"Check\", [], (error, id) => { job.jobId = id; log.push([\"set\"]) })"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[[\"set\"],[true,\"\",\"Text\"]]"));
        QCOMPARE(js(QStringLiteral("[job.running, job.fraction, job.stage]")), QStringLiteral("[false,1,\"Reading\"]"));
    }

    void jobWithProgress()
    {
        createReady(QStringLiteral("Updates"), jobCode);
        run(QStringLiteral("s.call(\"Install\", [], (error, id) => job.jobId = id)"));
        QTRY_COMPARE(js(QStringLiteral("[job.running, job.fraction, job.stage]")), QStringLiteral("[true,-1,\"\"]"));
        mock(QStringLiteral("Progress"), {QStringLiteral("other"), 0.9, QStringLiteral("Not mine")});
        mock(QStringLiteral("Progress"), {QStringLiteral("long"), 0.5, QStringLiteral("Downloading")});
        QTRY_COMPARE(js(QStringLiteral("[job.running, job.fraction, job.stage]")),
                     QStringLiteral("[true,0.5,\"Downloading\"]"));
        mock(QStringLiteral("Finish"), {QStringLiteral("long"), sessionName + QStringLiteral(".Error.Cancelled")});
        QTRY_COMPARE(js(QStringLiteral("[job.running, log]")),
                     QStringLiteral("[false,[[false,\"Cancelled\",\"Text\"]]]"));
        run(QStringLiteral("job.jobId = \"\""));
        QCOMPARE(js(QStringLiteral("[job.running, job.fraction, job.stage]")), QStringLiteral("[false,-1,\"\"]"));
        QCOMPARE(js(QStringLiteral("log.length")), QStringLiteral("1"));
    }

    void jobStartedElsewhere()
    {
        createReady(QStringLiteral("Updates"), jobCode);
        run(QStringLiteral("job.jobId = s.values.Jobs[0].id"));
        QCOMPARE(js(QStringLiteral("[job.running, job.fraction, job.stage]")), QStringLiteral("[true,0.25,\"Early\"]"));
    }

    void jobEndsWithTheService()
    {
        createReady(QStringLiteral("Updates"), jobCode);
        run(QStringLiteral("job.jobId = \"long\""));
        stopMock(sessionName);
        QTRY_COMPARE(js(QStringLiteral("[job.running, log]")),
                     QStringLiteral("[false,[[false,\"NotAvailable\",\"The service stopped\"]]]"));
    }

    void unknownJobEnds_data()
    {
        QTest::addColumn<QString>("service");
        QTest::newRow("with a list of jobs") << "Updates";
        QTest::newRow("without a list of jobs") << "Hardware";
    }

    void unknownJobEnds()
    {
        QFETCH(QString, service);
        createReady(service, jobCode);
        run(QStringLiteral("job.jobId = \"gone\""));
        // It could be new, so it is not refused at once.
        QCOMPARE(js(QStringLiteral("[job.running, log]")), QStringLiteral("[true,[]]"));
        QTRY_COMPARE_WITH_TIMEOUT(js(QStringLiteral("[job.running, log]")), unknownJob, jobTimeout);
    }

    // All of it waits in the queue of this program together.
    void jobThatEndsDuringTheLoad()
    {
        mock(QStringLiteral("HoldNextLoad"));
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Updates\" }\n") + jobCode);
        run(QStringLiteral("job.jobId = \"early\""));
        QTRY_VERIFY(loadIsHeld());
        mock(QStringLiteral("Finish"), {QStringLiteral("early"), QString()});
        mock(QStringLiteral("ReleaseLoad"));
        QTRY_COMPARE_WITH_TIMEOUT(js(QStringLiteral("[job.running, log]")),
                                  QStringLiteral("[false,[[true,\"\",\"Text\"]]]"), jobTimeout);
    }

    void jobIsAnnouncedLate()
    {
        createReady(QStringLiteral("Updates"), jobCode);
        run(QStringLiteral("job.jobId = \"late\""));
        mock(QStringLiteral("SetJob"), {QStringLiteral("late"), 0.75, QStringLiteral("Installing")});
        QTRY_COMPARE_WITH_TIMEOUT(js(QStringLiteral("[job.running, job.fraction, job.stage, log]")),
                                  QStringLiteral("[true,0.75,\"Installing\",[]]"), jobTimeout);
    }

    // The reply is all that is known of it for a long time.
    void silentJobGoesOn()
    {
        createReady(QStringLiteral("Hardware"),
                    jobCode + QStringLiteral("\nproperty NexusJob silent: NexusJob { id: silent; service: s }"));
        run(QStringLiteral("s.call(\"InstallDriver\", [\"driver\"], (error, id) => {"
                           "silent.jobId = id; job.jobId = \"gone\" })"));
        // The unknown job was set later, so the time of the other is over too.
        QTRY_COMPARE_WITH_TIMEOUT(js(QStringLiteral("[job.running, log]")), unknownJob, jobTimeout);
        QCOMPARE(js(QStringLiteral("[silent.jobId, silent.running]")), QStringLiteral("[\"long\",true]"));
    }

    void jobIsDecidedAfterTheLoad_data()
    {
        QTest::addColumn<QString>("job");
        QTest::addColumn<QString>("release");
        QTest::addColumn<QString>("expected");
        QTest::newRow("listed") << "old" << "ReleaseLoad" << "[true,0.25,[]]";
        QTest::newRow("unknown") << "gone" << "ReleaseLoad"
                                 << "[false,-1,[[false,\"NotFound\",\"The service does not know this job\"]]]";
        QTest::newRow("no answer") << "old" << "RefuseLoad"
                                   << "[false,-1,[[false,\"NotAvailable\",\"The service is not running\"]]]";
    }

    void jobIsDecidedAfterTheLoad()
    {
        QFETCH(QString, job);
        QFETCH(QString, release);
        QFETCH(QString, expected);
        mock(QStringLiteral("HoldNextLoad"));
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Updates\" }\n") + jobCode);
        run(QStringLiteral("job.jobId = \"%1\"").arg(job));
        QTRY_VERIFY(loadIsHeld());
        QCOMPARE(js(QStringLiteral("[job.running, job.fraction, log]")), QStringLiteral("[true,-1,[]]"));
        if (release == u"RefuseLoad") {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Cannot read .*Updates: As asked")));
        }
        mock(release);
        QTRY_COMPARE_WITH_TIMEOUT(js(QStringLiteral("[job.running, job.fraction, log]")), expected, jobTimeout);
    }

    void jobOfAStoppedService()
    {
        createReady(QStringLiteral("Updates"), jobCode);
        stopMock(sessionName);
        QTRY_COMPARE(js(QStringLiteral("s.ready")), QStringLiteral("false"));
        run(QStringLiteral("job.jobId = \"long\"; log.push(\"set\")"));
        QTRY_COMPARE(js(QStringLiteral("[job.running, log]")),
                     QStringLiteral("[false,[\"set\",[false,\"NotAvailable\",\"The service is not running\"]]]"));
    }

    void jobCanChangeInAHandler()
    {
        createReady(QStringLiteral("Updates"),
                    jobCode + QStringLiteral("\nproperty Connections c: Connections { target: job\n"
                                             "function onFractionChanged() { job.jobId = \"\" } }"));
        run(QStringLiteral("job.jobId = \"old\""));
        QCOMPARE(js(QStringLiteral("[job.jobId, job.running, job.fraction, job.stage, log]")),
                 QStringLiteral("[\"\",false,-1,\"\",[]]"));
    }

    void serviceCanChange()
    {
        createReady(QStringLiteral("Network"), QStringLiteral("property var state: s.values.State"));
        run(QStringLiteral("s.service = \"Power\""));
        QCOMPARE(js(QStringLiteral("[s.ready, state === undefined || state]")), QStringLiteral("[false,\"\"]"));
        QTRY_COMPARE(js(QStringLiteral("[s.ready, s.values.Brightness, s.values.AccessPoints === undefined]")),
                     QStringLiteral("[true,0.5,true]"));
    }

    void serviceCanChangeInAHandler_data()
    {
        QTest::addColumn<QString>("handler");
        QTest::addColumn<QString>("trigger");
        const QString crash = QStringLiteral("crash");
        const QString change = QStringLiteral("change");
        QTest::newRow("value while loading")
            << "onStateChanged: if (state === \"connected\") s.service = \"Power\"" << "";
        QTest::newRow("value of a stopped service")
            << "onStateChanged: if (armed && state === \"\") s.service = \"Power\"" << crash;
        QTest::newRow("ready") << "onReadyChanged: if (armed && !ready) s.service = \"Power\"" << crash;
        const QString lost = QStringLiteral("property Connections c: Connections { target: s\n"
                                            "function onLost() { if (root.armed) s.service = \"Power\" } }");
        QTest::newRow("lost") << lost << crash;
        QTest::newRow("lost by a change") << lost << change;
    }

    void serviceCanChangeInAHandler()
    {
        QFETCH(QString, handler);
        QFETCH(QString, trigger);
        create(QStringLiteral("property NexusService s: NexusService { id: s; service: \"Network\" }\n"
                              "property bool armed: false\n"
                              "property bool ready: s.ready\n"
                              "property string state: s.values.State\n"
                              "property Connections r: Connections { target: s\n"
                              "function onReadyChanged() {"
                              "if (s.ready) root.log.push([s.service, s.values.Brightness ?? null]) } }\n") +
               handler);
        if (!trigger.isEmpty()) {
            QTRY_COMPARE(js(QStringLiteral("s.ready")), QStringLiteral("true"));
            run(QStringLiteral("log = []; armed = true"));
            if (trigger == u"crash") {
                mock(QStringLiteral("Crash"));
            } else {
                run(QStringLiteral("s.service = \"Updates\""));
            }
        }
        // Ready once, with the values of the new service and none of the old.
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[[\"Power\",0.5]]"));
        QCOMPARE(js(QStringLiteral("[s.service, s.ready, Object.keys(s.values).includes(\"WifiEnabled\"),"
                                   "Object.keys(s.values).includes(\"AccessPoints\")]")),
                 QStringLiteral("[\"Power\",true,false,false]"));
        // It listens to the new service too.
        run(QStringLiteral("s.set(\"Brightness\", 1)"));
        QTRY_COMPARE(js(QStringLiteral("s.values.Brightness")), QStringLiteral("1"));
    }

    void recoveryUsesTheSystemBus()
    {
        createReady(QStringLiteral("Recovery"));
        QVERIFY(runs(recoveryName));
        QCOMPARE(js(QStringLiteral("s.values.Supported")), QStringLiteral("true"));
        run(QStringLiteral("s.call(\"CancelRestore\", [], error => log.push(error))"));
        QTRY_COMPARE(js(QStringLiteral("log")), QStringLiteral("[null]"));
    }

private:
    const QString unknownJob = QStringLiteral("[false,[[false,\"NotFound\",\"The service does not know this job\"]]]");
    const QString jobCode =
        QStringLiteral("property NexusJob job: NexusJob { id: job; service: s\n"
                       "onFinished: (success, error, message) => root.log.push([success, error, message]) }");
};

int main(int argc, char *argv[])
{
    if (!qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS")) {
        qFatal("Run this test through ctest: it needs a private bus.");
    }
    // One private bus plays both parts.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", qgetenv("DBUS_SESSION_BUS_ADDRESS"));
    const QGuiApplication app(argc, argv);
    TestNexusSystem test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_nexussystem.moc"
