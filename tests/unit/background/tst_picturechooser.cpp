#include "picturechooser.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

using namespace Qt::StringLiterals;

/// Stands in for the portal on the private bus. Its answers follow the
/// documentation of org.freedesktop.portal.FileChooser.
class FakePortal : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.FileChooser")

public:
    enum class Answer {
        BeforeReply,
        AfterReply,
        OtherPath, ///< As old portals do, which ignore the token.
        Never
    };
    Answer answer = Answer::AfterReply;
    uint response = 0;
    QString uri = u"file:///home/me/50%25.png"_s;
    int calls = 0;
    QString filterSignature;

    static QDBusConnection bus() { return QDBusConnection(u"portal"_s); }

    void respond()
    {
        QDBusMessage signal =
            QDBusMessage::createTargetedSignal(m_caller, m_request, u"org.freedesktop.portal.Request"_s, u"Response"_s);
        signal << response << QVariantMap{{u"uris"_s, response == 0 ? QStringList{uri} : QStringList()}};
        QVERIFY(bus().send(signal));
    }

public Q_SLOTS:
    Q_SCRIPTABLE QDBusObjectPath OpenFile(const QString & /*parent*/, const QString & /*title*/,
                                          const QVariantMap &options)
    {
        ++calls;
        filterSignature = options.value(u"filters"_s).value<QDBusArgument>().currentSignature();
        m_caller = message().service();
        const QString token = answer == Answer::OtherPath ? u"other"_s : options.value(u"handle_token"_s).toString();
        m_request = "/org/freedesktop/portal/desktop/request/%1/%2"_L1.arg(m_caller.mid(1).replace(u'.', u'_'), token);
        if (answer == Answer::BeforeReply) {
            respond();
        } else if (answer == Answer::AfterReply || answer == Answer::OtherPath) {
            QTimer::singleShot(100, this, &FakePortal::respond);
        }
        return QDBusObjectPath(m_request);
    }

private:
    QString m_caller;
    QString m_request;
};

class TestPictureChooser : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"portal"_s).isConnected());
    }

    void init()
    {
        m_portal = std::make_unique<FakePortal>();
        QVERIFY(FakePortal::bus().registerObject(u"/org/freedesktop/portal/desktop"_s, m_portal.get(),
                                                 QDBusConnection::ExportScriptableSlots));
        QVERIFY(FakePortal::bus().registerService(u"org.freedesktop.portal.Desktop"_s));
    }

    void cleanup()
    {
        FakePortal::bus().unregisterService(u"org.freedesktop.portal.Desktop"_s);
        FakePortal::bus().unregisterObject(u"/org/freedesktop/portal/desktop"_s);
    }

    void returnsPicture_data()
    {
        QTest::addColumn<int>("answer");
        QTest::newRow("before the reply") << int(FakePortal::Answer::BeforeReply);
        QTest::newRow("after the reply") << int(FakePortal::Answer::AfterReply);
        QTest::newRow("other path") << int(FakePortal::Answer::OtherPath);
    }

    void returnsPicture()
    {
        QFETCH(int, answer);
        m_portal->answer = FakePortal::Answer(answer);
        PictureChooser chooser;
        QSignalSpy chosen(&chooser, &PictureChooser::chosen);
        const QSignalSpy failed(&chooser, &PictureChooser::failed);
        for (int round = 1; round <= 2; ++round) {
            chooser.open(u"Choose"_s);
            chooser.open(u"Choose"_s); // One dialog at a time.
            QVERIFY(chooser.active());
            QTRY_COMPARE(chosen.count(), round);
            QVERIFY(!chooser.active());
            QCOMPARE(m_portal->calls, round);
        }
        QCOMPARE(chosen[0][0].toUrl(), QUrl::fromLocalFile(u"/home/me/50%.png"_s));
        QCOMPARE(m_portal->filterSignature, u"a(sa(us))"_s);
        QCOMPARE(failed.count(), 0);
    }

    void cancelIsNotAnError()
    {
        m_portal->response = 1;
        PictureChooser chooser;
        const QSignalSpy chosen(&chooser, &PictureChooser::chosen);
        const QSignalSpy failed(&chooser, &PictureChooser::failed);
        chooser.open(u"Choose"_s);
        QTRY_VERIFY(!chooser.active());
        QCOMPARE(chosen.count(), 0);
        QCOMPARE(failed.count(), 0);
    }

    void reportsFailure()
    {
        m_portal->response = 2;
        PictureChooser chooser;
        const QSignalSpy failed(&chooser, &PictureChooser::failed);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No file dialog"));
        chooser.open(u"Choose"_s);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!chooser.active());
    }

    void reportsMissingPortal()
    {
        FakePortal::bus().unregisterService(u"org.freedesktop.portal.Desktop"_s);
        PictureChooser chooser;
        const QSignalSpy failed(&chooser, &PictureChooser::failed);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No file dialog"));
        chooser.open(u"Choose"_s);
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 30000);
        QVERIFY(!chooser.active());
    }

    void reportsPortalThatEnds()
    {
        m_portal->answer = FakePortal::Answer::Never;
        PictureChooser chooser;
        const QSignalSpy failed(&chooser, &PictureChooser::failed);
        chooser.open(u"Choose"_s);
        QTRY_COMPARE(m_portal->calls, 1);
        QVERIFY(chooser.active());
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No file dialog"));
        FakePortal::bus().unregisterService(u"org.freedesktop.portal.Desktop"_s);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!chooser.active());
    }

private:
    std::unique_ptr<FakePortal> m_portal;
};

QTEST_GUILESS_MAIN(TestPictureChooser)
#include "tst_picturechooser.moc"
