#include "flatpaksource.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

QVariantMap serviceValues(bool installed = false)
{
    QVariantMap values{{u"Available"_s, true},
                       {u"Remotes"_s, QVariantList{QVariantMap{{u"name"_s, u"flathub"_s},
                                                               {u"title"_s, u"Flathub"_s},
                                                               {u"url"_s, u"https://dl.flathub.org/repo/"_s},
                                                               {u"enabled"_s, true}}}}};
    if (installed) {
        values.insert(u"Installed"_s,
                      QVariantList{QVariantMap{{u"id"_s, u"org.kde.kate"_s},
                                               {u"ref"_s, u"app/org.kde.kate/x86_64/stable"_s},
                                               {u"name"_s, u"Kate"_s},
                                               {u"version"_s, u"25.08"_s},
                                               {u"icon"_s, u"https://tracker.example/icon.png"_s},
                                               {u"installedBytes"_s, 1000},
                                               {u"kind"_s, u"app"_s}},
                                   QVariantMap{{u"id"_s, u"org.kde.Platform"_s}, {u"kind"_s, u"runtime"_s}}});
    }
    return values;
}

Operation operationFor(Operation::Kind kind)
{
    Operation operation;
    operation.kind = kind;
    operation.entry.key = u"org.kde.kate"_s;
    operation.entry.name = u"Kate"_s;
    operation.entry.offers = {{.source = FlatpakSourceId, .handle = u"org.kde.kate"_s, .version = {}}};
    return operation;
}

} // namespace

/// Plays the part of the service, so the order of its answers is exact.
class TestFlatpakSource : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_source = std::make_unique<FlatpakSource>();
        m_calls.clear();
        m_outcomes.clear();
        connect(m_source.get(), &FlatpakSource::callRequested, this,
                [this](int call, const QString &method, const QVariantList &arguments) {
                    m_calls.append({.number = call, .method = method, .arguments = arguments});
                });
        connect(m_source.get(), &SourceBackend::finished, this,
                [this](int job, const Outcome &outcome) { m_outcomes.append({job, outcome}); });
        m_source->setService(true, serviceValues());
    }

    void readsState()
    {
        QVERIFY(m_source->ready());
        QCOMPARE(m_source->flathub(), u"enabled"_s);
        m_source->setService(true, serviceValues(true));
        QCOMPARE(m_source->installed().size(), 1);
        const InstalledApplication kate = m_source->installed().value(u"org.kde.kate"_s);
        QCOMPARE(kate.version, u"25.08"_s);
        // A list must not contact servers.
        QVERIFY(kate.icon.isEmpty());

        QSignalSpy spy(m_source.get(), &SourceBackend::installedChanged);
        m_source->setService(true, serviceValues(true));
        QCOMPARE(spy.size(), 0);
        m_source->setService(true, {{u"Available"_s, false}});
        QVERIFY(!m_source->ready());
        QCOMPARE(m_source->flathub(), u"missing"_s);
    }

    void installs()
    {
        startInstall();
        QCOMPARE(m_calls.last().method, u"Install"_s);
        QCOMPARE(m_calls.last().arguments, QVariantList({u"flathub"_s, u"app/org.kde.kate/x86_64/stable"_s}));
        answer(u"job7"_s);

        QSignalSpy progress(m_source.get(), &SourceBackend::progress);
        m_source->receive(u"JobProgress"_s, {u"other"_s, 0.9, u"downloading"_s});
        QCOMPARE(progress.size(), 0);
        m_source->receive(u"JobProgress"_s, {u"job7"_s, 0.5, u"downloading"_s});
        QCOMPARE(progress.size(), 1);
        QCOMPARE(progress.first().at(1).toDouble(), 0.5);
        QCOMPARE(progress.first().at(2).toString(), u"Downloading"_s);
        m_source->receive(u"JobFinished"_s, {u"job7"_s, true, QString(), QString()});
        QCOMPARE(m_outcomes.size(), 1);
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::None);
        m_source->receive(u"JobFinished"_s, {u"job7"_s, true, QString(), QString()});
        QCOMPARE(m_outcomes.size(), 1);
    }

    void acceptsSignalsBeforeReply()
    {
        startInstall();
        m_source->receive(u"JobProgress"_s, {u"job7"_s, 0.5, u"downloading"_s});
        m_source->receive(u"JobFinished"_s, {u"foreign"_s, true, QString(), QString()});
        m_source->receive(u"JobFinished"_s, {u"job7"_s, false, u"io.github.davidgelmann.Nexus1.Error.Failed"_s,
                                             u"No space left on device"_s});
        QVERIFY(m_outcomes.isEmpty());
        answer(u"job7"_s);
        QCOMPARE(m_outcomes.size(), 1);
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::NoSpace);
    }

    void understandsErrors_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("message");
        QTest::addColumn<int>("error");
        const auto row = [](const char *tag, const QString &name, const QString &message, Outcome::Error error) {
            QTest::newRow(tag) << name << message << int(error);
        };
        row("no permission", u"NotAuthorized"_s, {}, Outcome::Error::NotAuthorized);
        row("busy", u"Busy"_s, {}, Outcome::Error::Busy);
        row("offline", u"Failed"_s, u"Could not resolve host: dl.flathub.org"_s, Outcome::Error::NoNetwork);
        row("other", u"Failed"_s, u"Something else"_s, Outcome::Error::Failed);
        row("unknown name", u"Strange"_s, {}, Outcome::Error::Failed);
        row("gone", u"ServiceUnknown"_s, {}, Outcome::Error::NotAvailable);
    }

    void understandsErrors()
    {
        QFETCH(const QString, name);
        QFETCH(const QString, message);
        QFETCH(const int, error);
        startInstall();
        m_source->reply(m_calls.last().number, {}, name, message);
        QCOMPARE(m_outcomes.size(), 1);
        QCOMPARE(int(m_outcomes.first().second.error), error);
    }

    void cancels()
    {
        startInstall();
        // Before the service has named the job.
        m_source->cancel(1);
        QCOMPARE(m_calls.last().method, u"Install"_s);
        answer(u"job7"_s);
        QCOMPARE(m_calls.last().method, u"CancelJob"_s);
        QCOMPARE(m_calls.last().arguments, QVariantList({u"job7"_s}));
        // Late progress must not offer to cancel once more.
        QSignalSpy progress(m_source.get(), &SourceBackend::progress);
        m_source->receive(u"JobProgress"_s, {u"job7"_s, 0.5, u"downloading"_s});
        QCOMPARE(progress.size(), 0);
        m_source->receive(u"JobFinished"_s, {u"job7"_s, false, u"x.Error.Cancelled"_s, QString()});
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::Cancelled);
    }

    void goesOnWhenCancellingFails()
    {
        startInstall();
        answer(u"job7"_s);
        m_source->cancel(1);
        QSignalSpy progress(m_source.get(), &SourceBackend::progress);
        m_source->reply(m_calls.last().number, {}, u"Failed"_s, {});
        QCOMPARE(progress.size(), 1);
        QVERIFY(progress.first().at(3).toBool());
        m_source->cancel(1);
        QCOMPARE(m_calls.last().method, u"CancelJob"_s);
        QCOMPARE(m_calls.size(), 4);
    }

    void refusesHostileTexts_data()
    {
        QTest::addColumn<QString>("icon");
        QTest::addColumn<bool>("accepted");
        QTest::newRow("name") << u"org.kde.kate"_s << true;
        QTest::newRow("file") << u"/var/lib/flatpak/kate.png"_s << true;
        QTest::newRow("https") << u"https://a.example/1.png"_s << false;
        QTest::newRow("data") << u"data:image/png;base64,AAAA"_s << false;
        QTest::newRow("server") << u"//a.example/1.png"_s << false;
        QTest::newRow("relative") << u"../kate.png"_s << false;
    }

    void refusesHostileTexts()
    {
        QFETCH(const QString, icon);
        QFETCH(const bool, accepted);
        const QFuture<QList<Entry>> future = m_source->search(u"kate"_s);
        answer(QVariantList{QVariantMap{{u"id"_s, u"org.kde.kate"_s},
                                        {u"ref"_s, u"app/org.kde.kate/x86_64/stable"_s},
                                        {u"name"_s, u"Kate\n"_s.repeated(5000)},
                                        {u"icon"_s, icon}},
                            QVariantMap{{u"id"_s, u"../../evil"_s}, {u"ref"_s, u"app/x/x86_64/stable"_s}}});
        QCOMPARE(future.result().size(), 1);
        const Entry entry = future.result().first();
        QVERIFY(entry.name.size() <= 200 && !entry.name.contains(u'\n'));
        QCOMPARE(entry.icon, accepted ? icon : QString());
    }

    void cancelsWhilePreparing()
    {
        m_source->start(1, operationFor(Operation::Kind::Install));
        m_source->cancel(1);
        answer(details());
        QCOMPARE(m_calls.size(), 1);
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::Cancelled);
    }

    void endsJobsWhenServiceStops()
    {
        startInstall();
        answer(u"job7"_s);
        m_source->setService(false, {});
        QCOMPARE(m_outcomes.size(), 1);
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::NotAvailable);
        m_source->start(2, operationFor(Operation::Kind::Refresh));
        QCOMPARE(m_outcomes.last().first, 2);
    }

    void triesOlderId()
    {
        m_source->start(1, operationFor(Operation::Kind::Install));
        m_source->reply(m_calls.last().number, {}, u"NotFound"_s, {});
        QCOMPARE(m_calls.last().arguments, QVariantList({u"org.kde.kate.desktop"_s}));
        m_source->reply(m_calls.last().number, {}, u"NotFound"_s, {});
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::NotFound);
    }

    void installsNothingElse_data()
    {
        QTest::addColumn<QString>("ref");
        QTest::newRow("other application") << u"app/org.example.Other/x86_64/stable"_s;
        QTest::newRow("runtime") << u"runtime/org.kde.kate/x86_64/stable"_s;
        QTest::newRow("longer") << u"app/org.kde.kate.Plugin/x86_64/stable"_s;
    }

    void installsNothingElse()
    {
        QFETCH(const QString, ref);
        m_source->start(1, operationFor(Operation::Kind::Install));
        QVariantMap map = details();
        map.insert(u"ref"_s, ref);
        answer(map);
        QCOMPARE(m_calls.size(), 1);
        QCOMPARE(m_outcomes.first().second.error, Outcome::Error::NotFound);
    }

    void removes()
    {
        m_source->setService(true, serviceValues(true));
        Operation operation = operationFor(Operation::Kind::Remove);
        operation.deleteData = true;
        m_source->start(1, operation);
        QCOMPARE(m_calls.last().method, u"Uninstall"_s);
        QCOMPARE(m_calls.last().arguments, QVariantList({u"app/org.kde.kate/x86_64/stable"_s, true}));
    }

    void readsDetails()
    {
        QFuture<OfferDetails> future = m_source->details(operationFor(Operation::Kind::Install).entry);
        QVariantMap map = details();
        map.insert(u"description"_s, u"<p>One</p>"_s);
        map.insert(u"screenshots"_s, QStringList{u"https://a.example/1.png"_s, u"http://a.example/2.png"_s,
                                                 u"file:///etc/passwd"_s, u"https:///3.png"_s});
        answer(map);
        QVERIFY(future.isFinished());
        QCOMPARE(future.result().texts.description.size(), 1);
        QCOMPARE(future.result().texts.screenshots.size(), 1);
    }

private:
    struct Call {
        int number = 0;
        QString method;
        QVariantList arguments;
    };

    static QVariantMap details()
    {
        return {
            {u"id"_s, u"org.kde.kate"_s}, {u"remote"_s, u"flathub"_s}, {u"ref"_s, u"app/org.kde.kate/x86_64/stable"_s}};
    }

    void answer(const QVariant &result) { m_source->reply(m_calls.last().number, result, {}, {}); }

    void startInstall()
    {
        m_source->start(1, operationFor(Operation::Kind::Install));
        QCOMPARE(m_calls.last().method, u"Details"_s);
        answer(details());
    }

    std::unique_ptr<FlatpakSource> m_source;
    QList<Call> m_calls;
    QList<std::pair<int, Outcome>> m_outcomes;
};

QTEST_GUILESS_MAIN(TestFlatpakSource)
#include "tst_flatpaksource.moc"
