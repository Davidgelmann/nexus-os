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
#include <QTest>

namespace
{
const QString sessionName = QStringLiteral("io.github.davidgelmann.Nexus1");
const QString recoveryName = QStringLiteral("io.github.davidgelmann.NexusRecovery1");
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

private Q_SLOTS:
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
                                        QStringLiteral("Hardware"), QStringLiteral("Network"), QStringLiteral("Power"),
                                        QStringLiteral("Updates"), QStringLiteral("Recovery")}));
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
        run(QStringLiteral("s.call(\"ActivateConnection\", [\"Busy\"])"));
        QTRY_COMPARE(mock(QStringLiteral("LastCall")).value(0).toString(), QStringLiteral("ActivateConnection(s)"));
        QTest::qWait(0);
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

    void serviceCanChange()
    {
        createReady(QStringLiteral("Network"), QStringLiteral("property var state: s.values.State"));
        run(QStringLiteral("s.service = \"Power\""));
        QCOMPARE(js(QStringLiteral("[s.ready, state === undefined || state]")), QStringLiteral("[false,\"\"]"));
        QTRY_COMPARE(js(QStringLiteral("[s.ready, s.values.Brightness, s.values.AccessPoints === undefined]")),
                     QStringLiteral("[true,0.5,true]"));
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
