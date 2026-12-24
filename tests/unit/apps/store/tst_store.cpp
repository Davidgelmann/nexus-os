#include "applicationdetails.h"
#include "apptest.h"
#include "fakesource.h"
#include "fixtures.h"
#include "store.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>

using namespace Qt::StringLiterals;

namespace
{

const QString kate = u"org.kde.kate"_s;
const QString gwenview = u"org.kde.gwenview"_s;
const QString digikam = u"org.kde.digikam"_s;

Outcome failure(Outcome::Error error)
{
    return {.error = error, .details = {}, .packages = {}};
}

} // namespace

/// The store with pretended sources and a real catalogue made for the tests.
class TestStore : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        Store::Parts parts;
        parts.catalogue = std::make_unique<Catalogue>(
            Catalogue::Options{.directory = fixtures::catalogueFolder(m_folder->path(), true), .flatpak = false});
        auto flatpak = std::make_unique<FakeSource>(FlatpakSourceId, SourceBackend::Ready);
        auto ubuntu = std::make_unique<FakeSource>(UbuntuSourceId, SourceBackend::Ready);
        m_flatpak = flatpak.get();
        m_ubuntu = ubuntu.get();
        parts.sources.push_back(std::move(flatpak));
        parts.sources.push_back(std::move(ubuntu));
        m_store = std::make_unique<Store>(std::move(parts));
        QTRY_VERIFY(!m_store->loading());
    }

    void readsCatalogue()
    {
        QCOMPARE(m_store->catalogueCount(), 17);
        QCOMPARE(m_store->ubuntuCount(), 14);
        QCOMPARE(m_store->flatpakCount(), 6);
        QCOMPARE(m_store->recent()->count(), 6);
        QCOMPARE(m_store->recent()->keyAt(0), kate);
        QCOMPARE(m_store->sourceText(*m_store->entry(kate)), u"Flatpak or Ubuntu"_s);
        QCOMPARE(m_store->sourceText(*m_store->entry(digikam)), u"Flatpak"_s);
    }

    void listsInstalled()
    {
        const QAbstractItemModelTester tester(m_store->installed());
        QCOMPARE(m_store->installed()->count(), 0);
        m_ubuntu->setInstalled({{u"kate"_s, {}}, {u"libc6"_s, {}}});
        QCOMPARE(m_store->installed()->keys(), QStringList({kate}));
        QCOMPARE(m_store->installedSources(kate), QStringList({u"ubuntu"_s}));

        // One that is in no catalogue.
        InstalledApplication own;
        own.name = u"Another"_s;
        m_flatpak->setInstalled({{u"org.example.Another"_s, own}});
        QCOMPARE(m_store->installed()->keys(), QStringList({u"org.example.Another"_s, kate}));
        m_flatpak->setInstalled({});
        QCOMPARE(m_store->installed()->keys(), QStringList({kate}));
    }

    void searches()
    {
        Entry own;
        own.key = u"org.example.Kater"_s;
        own.name = u"Kater"_s;
        own.offers = {{.source = FlatpakSourceId, .handle = own.key, .version = {}}};
        m_flatpak->found = {own};
        m_store->setSearchText(u"  kate "_s);
        QVERIFY(m_store->searching());
        QTRY_VERIFY(!m_store->searching());
        QTRY_VERIFY(m_store->searchResults()->keys().contains(own.key));
        QCOMPARE(m_store->searchResults()->keyAt(0), kate);
        QCOMPARE(m_store->searchResults()->keys().count(kate), 1);
        m_store->setSearchText({});
        QCOMPARE(m_store->searchResults()->count(), 0);
        QVERIFY(!m_store->searching());

        // Shorter than what AppStream looks for.
        m_store->setSearchText(u"kb"_s);
        QTRY_VERIFY(m_store->searchResults()->keys().contains(u"org.kde.kblocks"_s));
    }

    void showsCategory()
    {
        const auto categories = m_store->categories();
        for (const QVariant &value : categories) {
            const QVariantMap category = value.toMap();
            m_store->showCategory(category.value(u"id"_s).toString());
            QCOMPARE(m_store->categoryResults()->count(), category.value(u"count"_s).toInt());
        }
    }

    void queuesJobsPerSource()
    {
        JobQueue *jobs = m_store->jobs();
        const QAbstractItemModelTester tester(jobs);
        jobs->setDisplayTime(std::chrono::milliseconds(20));
        m_store->install(kate, u"ubuntu"_s);
        m_store->install(gwenview, u"ubuntu"_s);
        m_store->install(digikam, u"flatpak"_s);
        // One at a time per source, and one per application.
        m_store->install(kate, u"flatpak"_s);
        QCOMPARE(jobs->count(), 3);
        QCOMPARE(m_ubuntu->started.size(), 1);
        QCOMPARE(m_flatpak->started.size(), 1);
        QCOMPARE(jobs->jobs().at(1).state, JobQueue::Waiting);
        QVERIFY(m_store->jobs()->activeJob(kate) != nullptr);

        Q_EMIT m_ubuntu->progress(m_ubuntu->started.first().first, 0.25, u"Downloading"_s, true);
        QCOMPARE(jobs->activeJob(kate)->fraction, 0.25);

        Q_EMIT m_ubuntu->finished(m_ubuntu->started.first().first, {});
        QCOMPARE(m_ubuntu->started.size(), 2);
        QCOMPARE(m_ubuntu->started.last().second.entry.key, gwenview);
        // The first one leaves the list by itself.
        QTRY_COMPARE(jobs->count(), 2);
    }

    void cancelsJobs()
    {
        JobQueue *jobs = m_store->jobs();
        m_store->install(kate, u"ubuntu"_s);
        m_store->install(gwenview, u"ubuntu"_s);
        jobs->cancel(jobs->jobs().at(1).id);
        QCOMPARE(jobs->count(), 1);
        const int job = m_ubuntu->started.first().first;
        jobs->cancel(job);
        jobs->cancel(job);
        QCOMPARE(m_ubuntu->cancelled, QList<int>({job}));
        QVERIFY(!jobs->jobs().first().cancellable);
        Q_EMIT m_ubuntu->finished(job, failure(Outcome::Error::Cancelled));
        QCOMPARE(jobs->count(), 0);
    }

    void keepsFailuresUntilDismissed()
    {
        JobQueue *jobs = m_store->jobs();
        m_store->install(kate, u"ubuntu"_s);
        const int job = m_ubuntu->started.first().first;
        Q_EMIT m_ubuntu->finished(job, failure(Outcome::Error::NoNetwork));
        QCOMPARE(jobs->jobs().first().state, JobQueue::Failed);
        QVERIFY(jobs->jobs().first().error.contains("internet"_L1));
        QVERIFY(jobs->activeJob(kate) == nullptr);
        jobs->dismiss(job);
        QCOMPARE(jobs->count(), 0);
    }

    void addsFlathubAndGetsItsCatalogue()
    {
        m_store->enableFlathub();
        m_store->enableFlathub();
        QCOMPARE(m_flatpak->started.size(), 1);
        QVERIFY(m_store->refreshing());
        Q_EMIT m_flatpak->finished(m_flatpak->started.first().first, {});
        QCOMPARE(m_flatpak->started.size(), 2);
        QCOMPARE(m_flatpak->started.last().second.kind, Operation::Kind::Refresh);

        QVERIFY(QFile::remove(m_folder->filePath(u"catalogue/ubuntu.xml"_s)));
        Q_EMIT m_flatpak->finished(m_flatpak->started.last().first, {});
        QVERIFY(m_store->loading());
        QTRY_VERIFY(!m_store->loading());
        QCOMPARE(m_store->catalogueCount(), 6);
        QVERIFY(!m_store->refreshing());
    }

    void answersRequests()
    {
        QSignalSpy opened(m_store.get(), &Store::openApplication);
        QSignalSpy failed(m_store.get(), &Store::requestFailed);
        m_store->openRequest(u"appstream://org.kde.kate.desktop"_s);
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().toString(), kate);
        m_store->openRequest(u"appstream://../x"_s);
        QCOMPARE(failed.size(), 1);
        m_store->openRequest(u"appstream://org.example.Missing"_s);
        QTRY_COMPARE(failed.size(), 2);
        QCOMPARE(opened.size(), 1);
    }

    void waitsForServiceBeforeItGivesUp()
    {
        QSignalSpy failed(m_store.get(), &Store::requestFailed);
        m_flatpak->setState(SourceBackend::Checking);
        m_store->openRequest(u"org.example.Missing"_s);
        QTest::qWait(20);
        QCOMPARE(failed.size(), 0);
        m_flatpak->setState(SourceBackend::Unavailable);
        QTRY_COMPARE(failed.size(), 1);
    }

    void choosesSource()
    {
        ApplicationDetails details;
        details.setStore(m_store.get());
        details.setKey(kate);
        QCOMPARE(details.source(), u"flatpak"_s);
        QCOMPARE(details.sources(), QStringList({u"flatpak"_s, u"ubuntu"_s}));
        QTRY_VERIFY(!details.loading());
        QCOMPARE(details.license(), u"GPL-2.0-or-later"_s);
        QVERIFY(!details.installed());

        m_ubuntu->offerDetails.downloadBytes = 5;
        details.setSource(u"ubuntu"_s);
        QTRY_VERIFY(!details.loading());
        QCOMPARE(details.license(), u"LGPL-2.0-or-later"_s);
        QCOMPARE(details.downloadBytes(), 5);
        details.setSource(u"snap"_s);
        QCOMPARE(details.source(), u"ubuntu"_s);

        // The installed one is chosen when the page opens.
        InstalledApplication installed;
        installed.version = u"1.2"_s;
        m_ubuntu->setInstalled({{u"kate"_s, installed}});
        QVERIFY(details.installed());
        details.setKey(gwenview);
        QCOMPARE(details.source(), u"ubuntu"_s);
        details.setKey(kate);
        QCOMPARE(details.source(), u"ubuntu"_s);
        QCOMPARE(details.version(), u"1.2"_s);
        QCOMPARE(details.desktopId(), u"org.kde.kate.desktop"_s);
    }

    void fallsBackToUbuntuWithoutFlatpak()
    {
        m_flatpak->setState(SourceBackend::Unavailable);
        ApplicationDetails details;
        details.setStore(m_store.get());
        details.setKey(kate);
        QCOMPARE(details.source(), u"ubuntu"_s);
        details.setKey(digikam);
        QCOMPARE(details.source(), u"flatpak"_s);
        QVERIFY(!details.sourceReady());
    }

    void showsWhereLinksGo()
    {
        ApplicationDetails details;
        details.setStore(m_store.get());
        // The source fills what the catalogue leaves out.
        const auto open = [&](const QString &homepage) {
            Entry own;
            own.key = "org.example.Own"_L1 + QString::number(homepage.size());
            own.name = own.key;
            own.offers = {{.source = FlatpakSourceId, .handle = own.key, .version = {}}};
            m_flatpak->offerDetails.texts.homepage = homepage;
            m_flatpak->setInstalled({{own.key, {}}});
            details.setKey(own.key);
        };
        open(u"https://kate-editor.org/about/?a=b"_s);
        QTRY_COMPARE(details.homepageHost(), u"kate-editor.org"_s);
        for (const QString &bad : {u"https://kde.org@bad.example/"_s, u"javascript:alert(1)"_s, u"file:///etc/passwd"_s,
                                   u"https:///nohost"_s}) {
            open(bad);
            QTRY_VERIFY(!details.loading());
            QVERIFY2(details.homepage().isEmpty(), qPrintable(bad));
        }
    }

    void passesRemovalOn()
    {
        m_ubuntu->setInstalled({{u"gwenview"_s, {}}});
        ApplicationDetails details;
        details.setStore(m_store.get());
        details.setKey(gwenview);
        m_ubuntu->plan.packages = {u"other"_s};
        details.planRemoval();
        QTRY_VERIFY(!details.planning());
        QCOMPARE(details.alsoRemoved(), QStringList({u"other"_s}));

        m_store->remove(kate, u"ubuntu"_s, {}, false);
        QCOMPARE(m_ubuntu->started.size(), 0);
        m_store->remove(gwenview, u"ubuntu"_s, details.alsoRemoved(), false);
        QCOMPARE(m_ubuntu->started.size(), 1);
        QCOMPARE(m_ubuntu->started.first().second.confirmed, QStringList({u"other"_s}));
        QVERIFY(details.job() != 0);
    }

private:
    const apptest::TemporaryHome m_home;
    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<Store> m_store;
    FakeSource *m_flatpak = nullptr;
    FakeSource *m_ubuntu = nullptr;
};

QTEST_MAIN(TestStore)
#include "tst_store.moc"
