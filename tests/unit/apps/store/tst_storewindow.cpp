#include "storewindowtest.h"

/// Finding applications, and what the window says while something is missing.
class TestStoreWindow : public QObject, StoreWindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { prepare(); }
    void init() { LaunchRequest::instance().set({}, {}, {}); }
    void cleanup() { close(); }

    void saysWhatIsMissing()
    {
        QVERIFY(open(false));
        QTRY_VERIFY_WITH_TIMEOUT(text(u"The software services are not available"_s) != nullptr, 8000);
        picture(u"no-services"_s);
        click(u"Sources"_s);
        QTRY_VERIFY(visible(u"addFlathub"_s) == nullptr);
        QVERIFY(visible(u"refreshUbuntu"_s) == nullptr);
        settle();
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
};

QTEST_MAIN(TestStoreWindow)
#include "tst_storewindow.moc"
