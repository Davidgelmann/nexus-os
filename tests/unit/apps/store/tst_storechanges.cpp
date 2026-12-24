#include "storewindowtest.h"

/// Installing and removing in the window, with everything that can go wrong.
class TestStoreChanges : public QObject, StoreWindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { prepare(); }
    void init() { LaunchRequest::instance().set({}, {}, {}); }
    void cleanup() { close(); }

    void installsAndRemovesFlatpak()
    {
        startServices();
        m_flatpak->edit([](MockFlatpakState &state) { state.stepTime = 400; });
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

    void recoversWhenServiceStops()
    {
        startServices();
        m_flatpak->edit([](MockFlatpakState &state) { state.stepTime = 2000; });
        LaunchRequest::instance().set({}, {u"org.kde.kate"_s}, {});
        QVERIFY(open(true));
        QTRY_VERIFY(store().flatpakReady() && store().ubuntuReady());
        QTRY_VERIFY(visible(u"installButton"_s) != nullptr && visible(u"installButton"_s)->isEnabled());
        apptest::click(visible(u"installButton"_s));
        QTRY_VERIFY(!m_flatpak->log().isEmpty());
        m_flatpak.reset();
        QTRY_VERIFY(!store().flatpakReady());
        QTRY_VERIFY(store().jobs()->count() == 1 && store().jobs()->jobs().first().state == JobQueue::Failed);
        QCOMPARE(store().jobs()->jobs().first().reason, Outcome::Error::NotAvailable);
        // The applications are still there and can be opened.
        QCOMPARE(store().installed()->count(), 5);
        m_packageKit.reset();
        startServices();
        QTRY_VERIFY(store().flatpakReady());
        QTRY_COMPARE(store().installed()->count(), 5);
    }
};

QTEST_MAIN(TestStoreChanges)
#include "tst_storechanges.moc"
