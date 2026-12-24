#include "aptsource.h"
#include "apptest.h"
#include "fixtures.h"
#include "launchrequest.h"
#include "mockflatpak.h"
#include "mockpackagekit.h"
#include "privatebus.h"
#include "remoteimage.h"
#include "store.h"

#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQmlNetworkAccessManagerFactory>
#include <QStyleHints>

using namespace Qt::StringLiterals;

namespace
{

/// Answers https://pictures.example/NAME with files of a folder. Any other
/// address fails, so no test can reach the network.
class LocalPictures : public QNetworkAccessManager
{
public:
    LocalPictures(QString folder, QStringList *requests, QObject *parent)
        : QNetworkAccessManager(parent)
        , m_folder(std::move(folder))
        , m_requests(requests)
    {
    }

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request, QIODevice *data) override
    {
        m_requests->append(request.url().toString());
        const QString file =
            request.url().host() == "pictures.example"_L1 ? m_folder + request.url().path() : u"/missing"_s;
        return QNetworkAccessManager::createRequest(operation, QNetworkRequest(QUrl::fromLocalFile(file)), data);
    }

private:
    QString m_folder;
    QStringList *m_requests;
};

class LocalPicturesFactory : public QQmlNetworkAccessManagerFactory
{
public:
    explicit LocalPicturesFactory(QString folder)
        : m_folder(std::move(folder))
    {
    }
    QNetworkAccessManager *create(QObject *parent) override { return new LocalPictures(m_folder, &requests, parent); }

    QStringList requests;

private:
    QString m_folder;
};

QVariantMap known(const QString &id, const QString &name, const QString &summary, const QString &icon,
                  const QString &version)
{
    return {{u"id"_s, id},
            {u"ref"_s, "app/"_L1 + id + "/x86_64/stable"_L1},
            {u"remote"_s, u"flathub"_s},
            {u"name"_s, name},
            {u"summary"_s, summary},
            {u"icon"_s, icon},
            {u"installed"_s, false},
            {u"description"_s, u"<p>A description from the service.</p>"_s},
            {u"developer"_s, u"KDE"_s},
            {u"license"_s, u"GPL-2.0-or-later"_s},
            {u"homepage"_s, QString()},
            {u"screenshots"_s, QStringList()},
            {u"version"_s, version}};
}

} // namespace

/// The real window with the real sources, against pretended services on buses
/// of their own and a catalogue made for the tests.
class TestStoreWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        m_sessionBus = std::make_unique<PrivateBus>("DBUS_SESSION_BUS_ADDRESS");
        m_systemBus = std::make_unique<PrivateBus>("DBUS_SYSTEM_BUS_ADDRESS");
        QVERIFY(!m_sessionBus->address().isEmpty() && !m_systemBus->address().isEmpty());
        const QString pictures = m_home.path() + "/pictures"_L1;
        QVERIFY(QDir().mkpath(pictures));
        QVERIFY(fixtures::screenshot({1200, 750}, QColor(24, 30, 36), QColor(60, 140, 190))
                    .save(pictures + "/kate-1.png"_L1));
        QVERIFY(fixtures::screenshot({900, 750}, QColor(244, 246, 247), QColor(70, 160, 130))
                    .save(pictures + "/kate-2.png"_L1));
        QFile large(pictures + "/large.png"_L1);
        QVERIFY(large.open(QIODevice::WriteOnly) && large.resize(RemoteImage::MaximumBytes + 1));
        QFile text(pictures + "/text.svg"_L1);
        QVERIFY(text.open(QIODevice::WriteOnly) && text.write("<svg xmlns='http://www.w3.org/2000/svg'/>") > 0);
    }

    void init() { LaunchRequest::instance().set({}, {}, {}); }

    void cleanup()
    {
        m_engine.reset();
        m_flatpak.reset();
        m_packageKit.reset();
        Store::setPartsFactory({});
    }

    void saysWhatIsMissing()
    {
        QVERIFY(open(false));
        QTRY_VERIFY_WITH_TIMEOUT(text(u"The software services are not available"_s) != nullptr, 8000);
        picture(u"no-services"_s);
        click(u"Sources"_s);
        QTRY_VERIFY(visible(u"addFlathub"_s) == nullptr);
        QVERIFY(visible(u"refreshUbuntu"_s) == nullptr);
        picture(u"sources-no-services"_s);
    }

    void startsOnFreshSystem()
    {
        startServices();
        m_flatpak->edit([](MockFlatpakState &state) { state.remotes.clear(); });
        QVERIFY(open(false));
        QTRY_VERIFY(visible(u"getCatalogue"_s) != nullptr);
        QTRY_VERIFY(visible(u"addFlathubHere"_s) != nullptr);
        picture(u"fresh"_s);

        fixtures::catalogueFolder(m_home.path(), true);
        apptest::click(visible(u"getCatalogue"_s));
        QTRY_VERIFY(visible(u"category-graphics"_s) != nullptr || store().catalogueCount() > 0);
        QVERIFY(m_flatpak->log().contains(u"refresh"_s));
        QVERIFY(m_packageKit->log().contains(u"refresh"_s));
        QTRY_VERIFY(visible(u"flathubHint"_s) != nullptr);
        settle();
        picture(u"flathub-missing"_s);

        click(u"Sources"_s);
        QTRY_VERIFY(visible(u"addFlathub"_s) != nullptr);
        settle();
        picture(u"sources-no-flathub"_s);
        apptest::click(visible(u"addFlathub"_s));
        QTRY_VERIFY(m_flatpak->log().contains(u"enable flathub"_s));
        QTRY_VERIFY(visible(u"addFlathub"_s) == nullptr);
        QTRY_COMPARE(m_flatpak->log().count(u"refresh"_s), 2);
    }

    void discovers()
    {
        startServices();
        QVERIFY(open(true));
        QTRY_VERIFY(!store().loading() && store().ubuntuReady() && store().flatpakReady());
        settle();
        picture(u"discover"_s);

        const QString category = store().categories().first().toMap().value(u"id"_s).toString();
        QQuickItem *tile = visible("category-"_L1 + category);
        QVERIFY(tile != nullptr);
        apptest::click(tile);
        QTRY_VERIFY(visible(u"categoryGrid"_s) != nullptr);
        settle();
        picture(u"category"_s);
        // Escape goes back to the categories.
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(visible(u"categoryGrid"_s) == nullptr);
        QVERIFY(m_pictures->requests.isEmpty());
    }

    void searchesByKeyboard()
    {
        startServices();
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().catalogueCount() > 0);
        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(visible(u"searchField"_s) != nullptr && visible(u"searchField"_s)->hasActiveFocus());
        type(u"game"_s);
        QTRY_VERIFY(store().searchResults()->count() > 1);
        settle();
        picture(u"search"_s);
        QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
        type(u"xyzzy"_s);
        QTRY_VERIFY(text(u"Nothing found"_s) != nullptr);
        settle();
        picture(u"search-nothing"_s);
        QTest::keyClick(m_window, Qt::Key_A, Qt::ControlModifier);
        type(u"kat"_s);
        QTRY_COMPARE(store().searchResults()->keyAt(0), u"org.kde.kate"_s);
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(visible(u"applicationName"_s) != nullptr);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(visible(u"applicationName"_s) == nullptr);
        QVERIFY(visible(u"searchGrid"_s)->hasActiveFocus());
    }

    void installsAndRemovesFlatpak()
    {
        startServices();
        m_flatpak->edit([](MockFlatpakState &state) { state.stepTime = 150; });
        LaunchRequest::instance().set({}, {u"appstream://org.kde.kate"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr);
        QTRY_VERIFY(visible(u"sourceChoice"_s) != nullptr);
        QTRY_COMPARE(m_pictures->requests.size(), 2);
        QTest::qWait(700);
        settle();
        picture(u"application"_s);

        apptest::click(visible(u"installButton"_s));
        QTRY_VERIFY(visible(u"applicationJob"_s) != nullptr);
        QTRY_VERIFY(store().jobs()->count() == 1 && store().jobs()->jobs().first().fraction > 0.2);
        QTest::qWait(250);
        picture(u"installing"_s);
        QTRY_VERIFY(visible(u"openButton"_s) != nullptr);
        QVERIFY(m_flatpak->log().contains(u"install flathub app/org.kde.kate/x86_64/stable"_s));

        apptest::click(visible(u"removeButton"_s));
        QTRY_VERIFY(visible(u"deleteData"_s) != nullptr);
        settle();
        QVERIFY(!visible(u"deleteData"_s)->property("checked").toBool());
        picture(u"remove-flatpak"_s);
        apptest::click(visible(u"dialogConfirm"_s));
        QTRY_VERIFY(m_flatpak->log().contains(u"uninstall app/org.kde.kate/x86_64/stable"_s));
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr);
    }

    void survivesJobsThatEndBeforeTheReply()
    {
        startServices();
        m_flatpak->edit([](MockFlatpakState &state) { state.stepTime = 0; });
        LaunchRequest::instance().set({}, {u"org.kde.elisa"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr && visible(u"installButton"_s)->isEnabled());
        apptest::click(visible(u"installButton"_s));
        QTRY_VERIFY(visible(u"openButton"_s) != nullptr);
        QCOMPARE(store().jobs()->activeJob(u"org.kde.elisa"_s), nullptr);
    }

    void cancelsAndReportsFailures()
    {
        startServices();
        m_flatpak->edit([](MockFlatpakState &state) { state.stepTime = 100; });
        LaunchRequest::instance().set({}, {u"org.kde.kate"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr && visible(u"installButton"_s)->isEnabled());
        apptest::click(visible(u"installButton"_s));
        QTRY_VERIFY(visible(u"cancelButton"_s) != nullptr && visible(u"cancelButton"_s)->isEnabled());
        QTRY_VERIFY(!m_flatpak->log().isEmpty());
        apptest::click(visible(u"cancelButton"_s));
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr);
        QTRY_COMPARE(store().jobs()->count(), 0);

        m_flatpak->edit([](MockFlatpakState &state) { state.nextError = u"NotAuthorized"_s; });
        apptest::click(visible(u"installButton"_s));
        QTRY_VERIFY(store().jobs()->count() == 1 && store().jobs()->jobs().first().state == JobQueue::Failed);
        QTest::qWait(300);
        picture(u"failed"_s);
        apptest::click(visible(u"jobButton"_s));
        QTRY_COMPARE(store().jobs()->count(), 0);
    }

    void removesUbuntuPackage()
    {
        startServices();
        LaunchRequest::instance().set({}, {u"org.kde.gwenview"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"removeButton"_s) != nullptr);
        apptest::click(visible(u"removeButton"_s));
        QTRY_VERIFY(visible(u"removalList"_s) != nullptr);
        settle();
        picture(u"remove-ubuntu"_s);
        apptest::click(visible(u"dialogConfirm"_s));
        QTRY_VERIFY(!m_packageKit->isInstalled(u"gwenview"_s));
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr);
    }

    void refusesToRemoveTheDesktop()
    {
        startServices();
        LaunchRequest::instance().set({}, {u"org.kde.dolphin"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"removeButton"_s) != nullptr);
        apptest::click(visible(u"removeButton"_s));
        QTRY_VERIFY(visible(u"removalList"_s) != nullptr);
        settle();
        QVERIFY(!visible(u"dialogConfirm"_s)->isEnabled());
        picture(u"remove-blocked"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(visible(u"dialogConfirm"_s) == nullptr);
        QVERIFY(m_packageKit->isInstalled(u"dolphin"_s));
    }

    void listsInstalled()
    {
        startServices();
        LaunchRequest::instance().set(u"installed"_s, {}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().installed()->count() == 5);
        settle();
        picture(u"installed"_s);
        click(u"Sources"_s);
        QTRY_VERIFY(visible(u"refreshFlatpak"_s) != nullptr);
        settle();
        picture(u"sources"_s);
    }

    void showsLargeScreenshots()
    {
        startServices();
        LaunchRequest::instance().set({}, {u"org.kde.kate"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"screenshots"_s) != nullptr);
        QTRY_COMPARE(m_pictures->requests.size(), 2);
        QTest::qWait(700);
        QQuickItem *strip = visible(u"screenshots"_s);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, strip->mapToScene(QPointF(80, 80)).toPoint());
        QTRY_VERIFY(visible(u"screenshotViewer"_s) != nullptr);
        QTest::qWait(500);
        picture(u"screenshot"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(visible(u"screenshotViewer"_s) == nullptr);
    }

    void refusesUnsafePictures_data()
    {
        QTest::addColumn<QUrl>("source");
        QTest::addColumn<bool>("good");
        QTest::newRow("good") << QUrl(u"https://pictures.example/kate-1.png"_s) << true;
        QTest::newRow("not https") << QUrl(u"http://pictures.example/kate-1.png"_s) << false;
        QTest::newRow("local file") << QUrl(u"file:///etc/hostname"_s) << false;
        QTest::newRow("too large") << QUrl(u"https://pictures.example/large.png"_s) << false;
        QTest::newRow("other format") << QUrl(u"https://pictures.example/text.svg"_s) << false;
        QTest::newRow("missing") << QUrl(u"https://pictures.example/none.png"_s) << false;
    }

    void refusesUnsafePictures()
    {
        QFETCH(const QUrl, source);
        QFETCH(const bool, good);
        LocalPicturesFactory factory(m_home.path() + "/pictures"_L1);
        QQmlEngine engine;
        engine.setNetworkAccessManagerFactory(&factory);
        RemoteImage image;
        QQmlEngine::setContextForObject(&image, engine.rootContext());
        image.setSource(source);
        QTRY_COMPARE(image.status(), good ? RemoteImage::Ready : RemoteImage::Failed);
        QCOMPARE(image.aspectRatio() > 0, good);
        QCOMPARE(factory.requests.isEmpty(), source.scheme() != "https"_L1);
        engine.setNetworkAccessManagerFactory(nullptr);
    }

    void explainsUnknownApplication()
    {
        startServices();
        LaunchRequest::instance().set({}, {u"appstream://org.example.Missing"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"notice"_s) != nullptr);
        settle();
        picture(u"unknown"_s);
    }

private:
    Store &store() { return *m_engine->singletonInstance<Store *>("Nexus.Store", "Store"); }

    void startServices()
    {
        MockPackages packages;
        packages.packages = {
            {u"kate"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = false, .size = 9400000}},
            {u"gwenview"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 7000000}},
            {u"dolphin"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 8000000}},
            {u"okular"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 8000000}},
            {u"kpat"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 8000000}},
        };
        packages.removedWith.insert(u"gwenview"_s, {u"gwenview-plugins"_s, u"kamera"_s});
        packages.removedWith.insert(u"dolphin"_s, {u"nexus-files"_s, u"plasma-desktop"_s});
        m_packageKit = std::make_unique<MockPackageKit>(m_systemBus->address(), packages);

        MockFlatpakState flatpak;
        flatpak.remotes = {{{u"name"_s, u"flathub"_s},
                            {u"title"_s, u"Flathub"_s},
                            {u"url"_s, u"https://dl.flathub.org/repo/"_s},
                            {u"enabled"_s, true}}};
        flatpak.known = {
            known(u"org.kde.kate"_s, u"Kate"_s, u"Text editor for documents and code"_s, u"kate"_s, u"25.08.3"_s),
            known(u"org.kde.elisa"_s, u"Elisa"_s, u"Play your music"_s, u"org.kde.elisa"_s, u"25.08.2"_s),
        };
        flatpak.installed = {{{u"ref"_s, u"app/org.kde.krita/x86_64/stable"_s},
                              {u"id"_s, u"org.kde.krita"_s},
                              {u"name"_s, u"Krita"_s},
                              {u"version"_s, u"5.2.14"_s},
                              {u"summary"_s, u"Paint and draw illustrations"_s},
                              {u"icon"_s, u"kolourpaint"_s},
                              {u"installedBytes"_s, qulonglong(300000000)},
                              {u"remote"_s, u"flathub"_s},
                              {u"kind"_s, u"app"_s}}};
        m_flatpak = std::make_unique<MockFlatpak>(m_sessionBus->address(), flatpak);
    }

    bool open(bool withCatalogue)
    {
        QDir(m_home.path() + "/catalogue"_L1).removeRecursively();
        QDir().mkpath(m_home.path() + "/catalogue"_L1);
        const QString folder =
            withCatalogue ? fixtures::catalogueFolder(m_home.path(), true) : m_home.path() + "/catalogue"_L1;
        Store::setPartsFactory([folder] {
            Store::Parts parts;
            parts.catalogue =
                std::make_unique<Catalogue>(Catalogue::Options{.directory = folder, .flatpak = false});
            parts.sources.push_back(std::make_unique<FlatpakSource>());
            parts.sources.push_back(std::make_unique<AptSource>());
            return parts;
        });
        m_pictures = std::make_unique<LocalPicturesFactory>(m_home.path() + "/pictures"_L1);
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setNetworkAccessManagerFactory(m_pictures.get());
        m_window = apptest::loadWindow(*m_engine, "Nexus.Store");
        return m_window != nullptr;
    }

    QQuickItem *visible(const QString &name) { return apptest::findByName(m_window, name); }
    QQuickItem *text(const QString &content) { return apptest::findByText(m_window, content); }
    void click(const QString &label) { apptest::click(text(label)); }
    void type(const QString &letters)
    {
        for (const QChar letter : letters) {
            QTest::keyClick(m_window, letter.toLatin1());
        }
    }
    /// Longer than the longest animation.
    static void settle() { QTest::qWait(650); }

    /// Light and dark, wide and narrow.
    void picture(const QString &name)
    {
        const QSize wide(1080, 720);
        for (const bool dark : {false, true}) {
            QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
            for (const bool narrow : {false, true}) {
                m_window->resize(narrow ? QSize(480, 720) : wide);
                QTest::qWait(60);
                QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                             "store-"_L1 + name + (narrow ? "-narrow"_L1 : ""_L1) +
                                                 (dark ? "-dark"_L1 : "-light"_L1)));
            }
        }
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
        m_window->resize(wide);
        QTest::qWait(60);
    }

    const apptest::TemporaryHome m_home;
    std::unique_ptr<PrivateBus> m_sessionBus;
    std::unique_ptr<PrivateBus> m_systemBus;
    std::unique_ptr<MockFlatpak> m_flatpak;
    std::unique_ptr<MockPackageKit> m_packageKit;
    std::unique_ptr<LocalPicturesFactory> m_pictures;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
};

QTEST_MAIN(TestStoreWindow)
#include "tst_storewindow.moc"
