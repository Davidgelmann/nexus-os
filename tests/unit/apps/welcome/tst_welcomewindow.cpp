#include "welcometest.h"

using namespace Qt::StringLiterals;

namespace
{

constexpr int StepCount = 6;

QStringList linkedApplications()
{
    return {u"io.github.davidgelmann.NexusControlCenter"_s, u"io.github.davidgelmann.NexusTerminal"_s,
            u"io.github.davidgelmann.NexusSettings"_s,      u"io.github.davidgelmann.NexusUpdateCenter"_s,
            u"io.github.davidgelmann.NexusFiles"_s,         u"io.github.davidgelmann.NexusStore"_s};
}

} // namespace

/// Walks through the real window without any of the NEXUS services.
class TestWelcomeWindow : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<welcometest::Environment> m_environment;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

    [[nodiscard]] bool load(const QVariantMap &properties = {})
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setInitialProperties(properties);
        m_window = apptest::loadWindow(*m_engine, "Nexus.Welcome");
        return m_window != nullptr;
    }

    [[nodiscard]] int step() const { return m_window->property("step").toInt(); }
    [[nodiscard]] QQuickItem *item(const char *name) const
    {
        return apptest::findByName(m_window, QString::fromLatin1(name));
    }
    [[nodiscard]] QByteArray appearance() const { return m_environment->read(u"config/nexus-os/nexus-shell.conf"_s); }
    [[nodiscard]] QByteArray saved() const { return m_environment->read(u"config/nexus-os/NexusWelcome.conf"_s); }

    /// Presses Tab until the item has focus.
    [[nodiscard]] bool tabTo(const char *name) const
    {
        constexpr int maximum = 30;
        for (int i = 0; i < maximum; ++i) {
            const QQuickItem *focused = m_window->activeFocusItem();
            if (focused != nullptr && focused->objectName() == QString::fromLatin1(name)) {
                return true;
            }
            QTest::keyClick(m_window, Qt::Key_Tab);
        }
        return false;
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_environment = std::make_unique<welcometest::Environment>();
        QVERIFY(m_environment->ready());
        for (const QString &id : linkedApplications()) {
            QVERIFY(m_environment->install(id));
        }
        QVERIFY(m_environment->install(u"calamares"_s));
    }

    void init()
    {
        QFile::remove(m_environment->path(u"config/nexus-os/nexus-shell.conf"_s));
        QFile::remove(m_environment->path(u"config/nexus-os/NexusWelcome.conf"_s));
    }

    void cleanup()
    {
        m_engine.reset();
        m_window = nullptr;
    }

    void enterWalksThroughAllSteps()
    {
        QVERIFY(load());
        QCOMPARE(m_window->activeFocusItem(), item("nextButton"));
        QVERIFY(item("backButton") == nullptr);
        for (int i = 0; i < StepCount - 1; ++i) {
            QCOMPARE(step(), i);
            QVERIFY(!saved().contains("finished=true"));
            QTest::keyClick(m_window, Qt::Key_Return);
            QCOMPARE(step(), i + 1);
            QCOMPARE(m_window->activeFocusItem(), item("nextButton"));
        }
        QVERIFY(saved().contains("finished=true"));
        QVERIFY(item("skipButton") == nullptr);

        // A held key does not close the window while the last step appears.
        QTest::keyClick(m_window, Qt::Key_Return);
        QVERIFY(m_window->isVisible());
        QTRY_VERIFY(welcometest::settled(m_window));
        QTest::keyClick(m_window, Qt::Key_Return);
        QVERIFY(!m_window->isVisible());
    }

    void shortcutsGoBackAndForward()
    {
        QVERIFY(load());
        QTest::keySequence(m_window, QKeySequence(u"Alt+Right"_s));
        QCOMPARE(step(), 1);
        // Focus on a page must not stay behind when the page leaves.
        QTRY_VERIFY(welcometest::settled(m_window));
        QVERIFY(tabTo("reducedMotion"));
        QTest::keySequence(m_window, QKeySequence(u"Alt+Right"_s));
        QCOMPARE(step(), 2);
        QCOMPARE(m_window->activeFocusItem(), item("nextButton"));
        QTest::keySequence(m_window, QKeySequence(u"Alt+Left"_s));
        QTest::keySequence(m_window, QKeySequence(u"Alt+Left"_s));
        QCOMPARE(step(), 0);
        QTest::keySequence(m_window, QKeySequence(u"Alt+Left"_s));
        QCOMPARE(step(), 0);
        QCOMPARE(m_window->activeFocusItem(), item("nextButton"));
    }

    void skipGoesToTheEnd()
    {
        QVERIFY(load());
        QVERIFY(tabTo("skipButton"));
        QTest::keyClick(m_window, Qt::Key_Space);
        QCOMPARE(step(), StepCount - 1);
        QVERIFY(saved().contains("finished=true"));
    }

    void paneFitsTheContentOfEveryStep()
    {
        QVERIFY(load());
        for (const QSize size : {QSize(1080, 720), QSize(480, 720), QSize(400, 420)}) {
            m_window->resize(size);
            for (int i = 0; i < StepCount; ++i) {
                QVERIFY(welcometest::goTo(m_window, i));
                const auto *pane = item("pane");
                const auto goal = [pane] { return pane->property("goal").toRectF(); };
                QTRY_COMPARE(pane->x(), goal().x());
                QTRY_COMPARE(pane->width(), goal().width());
                QTRY_COMPARE(pane->height(), goal().height());
                QVERIFY(pane->x() >= 0 && pane->x() + pane->width() <= size.width());
            }
        }
    }

    void lookIsAppliedAndSaved()
    {
        QVERIFY(load());
        QVERIFY(welcometest::goTo(m_window, 1));
        QVERIFY(tabTo("mode1"));
        QTest::keyClick(m_window, Qt::Key_Right);
        QVERIFY(appearance().contains("colorMode=Dark"));
        QTRY_VERIFY(item("mode2")->property("current").toBool());
        QCOMPARE(m_window->activeFocusItem(), item("mode2"));
        apptest::click(item("mode1"));
        QVERIFY(appearance().contains("colorMode=Light"));
        QTRY_VERIFY(item("mode1")->property("current").toBool());

        apptest::click(item("reducedTransparency"));
        QVERIFY(appearance().contains("reducedTransparency=true"));
        QVERIFY(tabTo("reducedMotion"));
        QTest::keyClick(m_window, Qt::Key_Space);
        QVERIFY(appearance().contains("reducedMotion=true"));
        QTest::qWait(200); // The file is read again.
        QVERIFY(item("reducedMotion")->property("checked").toBool());

        // Another program changes the setting.
        QVERIFY(m_environment->write(u"config/nexus-os/nexus-shell.conf"_s, "[appearance]\nreducedMotion=false\n"));
        QTRY_VERIFY(!item("reducedMotion")->property("checked").toBool());
    }

    void paneFlowsBetweenSteps()
    {
        QVERIFY(load());
        QTest::qWait(500);
        const auto *pane = item("pane");
        const qreal before = pane->width();
        m_window->setProperty("step", 1);
        const qreal after = pane->property("goal").toRectF().width();
        QVERIFY(after > before);
        QTRY_VERIFY_WITH_TIMEOUT(pane->width() > before + 20, 400);
        QVERIFY(pane->width() < after);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"welcome-transition"_s));
        QTRY_COMPARE(pane->width(), after);
    }

    void reducedMotionChangesStepsAtOnce()
    {
        QVERIFY(m_environment->write(u"config/nexus-os/nexus-shell.conf"_s, "[appearance]\nreducedMotion=true\n"));
        QVERIFY(load());
        m_window->setProperty("step", 1);
        QVERIFY(welcometest::settled(m_window));
        const auto *pane = item("pane");
        QCOMPARE(pane->width(), pane->property("goal").toRectF().width());
    }

    void missingServicesOfferNothing()
    {
        QVERIFY(load());
        QVERIFY(welcometest::goTo(m_window, 2));
        QCOMPARE(item("networkState")->property("title").toString(), u"Network state unknown"_s);
        QVERIFY(item("networkSettings") == nullptr);
        QVERIFY(welcometest::goTo(m_window, 3));
        QCOMPARE(item("flathubState")->property("title").toString(), u"Flathub cannot be set up now"_s);
        QVERIFY(item("enableFlathub") == nullptr);
    }

    void showAtLoginIsSaved()
    {
        QVERIFY(load());
        QVERIFY(welcometest::goTo(m_window, StepCount - 1));
        QVERIFY(!item("showAtLogin")->property("checked").toBool());
        QVERIFY(tabTo("showAtLogin"));
        QTest::keyClick(m_window, Qt::Key_Space);
        QVERIFY(saved().contains("showAtLogin=true"));
        QVERIFY(item("showAtLogin")->property("checked").toBool());
        QTest::keyClick(m_window, Qt::Key_Space);
        QVERIFY(saved().contains("showAtLogin=false"));
    }

    void linksStartApplications()
    {
        QVERIFY(load());
        QVERIFY(welcometest::goTo(m_window, 3));
        apptest::click(item("openStore"));
        QTRY_VERIFY(m_environment->started(u"io.github.davidgelmann.NexusStore"_s));
        QVERIFY(welcometest::goTo(m_window, 4));
        apptest::click(item("placeio.github.davidgelmann.NexusTerminal"));
        QTRY_VERIFY(m_environment->started(u"io.github.davidgelmann.NexusTerminal"_s));
        QVERIFY(welcometest::goTo(m_window, 5));
        apptest::click(item("placeio.github.davidgelmann.NexusSettings"));
        QTRY_VERIFY(m_environment->started(u"io.github.davidgelmann.NexusSettings"_s));
    }

    void installerIsOfferedOnlyOnALiveMedium()
    {
        QVERIFY(load());
        QVERIFY(item("installButton") == nullptr);
        cleanup();

        QVERIFY(load({{u"live"_s, true}, {u"installer"_s, u"not-installed"_s}}));
        QVERIFY(item("installButton") == nullptr);
        cleanup();

        QVERIFY(load({{u"live"_s, true}}));
        QTRY_VERIFY(item("installButton") != nullptr);
        QVERIFY(welcometest::savePicture(m_window, u"live-light"_s));
        apptest::click(item("installButton"));
        QTRY_VERIFY(m_environment->started(u"calamares"_s));
    }

    void missingApplicationIsReported()
    {
        QVERIFY(load());
        QVERIFY(welcometest::goTo(m_window, 3));
        QMetaObject::invokeMethod(m_window, "open", Q_ARG(QString, u"does.not.exist"_s));
        QVERIFY(item("problem") != nullptr);
        QVERIFY(item("problem")->property("text").toString().contains(u"not installed"_s));
        QVERIFY(welcometest::goTo(m_window, 4));
        QVERIFY(item("problem") == nullptr);
    }

    void pictures_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QSize>("size");
        QTest::newRow("light") << u"Light"_s << QSize(1080, 720);
        QTest::newRow("dark") << u"Dark"_s << QSize(1080, 720);
        QTest::newRow("narrow-light") << u"Light"_s << QSize(480, 720);
        QTest::newRow("narrow-dark") << u"Dark"_s << QSize(480, 720);
    }

    void pictures()
    {
        QFETCH(const QString, mode);
        QFETCH(const QSize, size);
        QVERIFY(m_environment->write(u"config/nexus-os/nexus-shell.conf"_s,
                                     "[appearance]\ncolorMode=" + mode.toLatin1() + "\n"));
        QVERIFY(load());
        m_window->resize(size);
        QTest::qWait(500); // The name rises when the window opens.
        const QStringList names = m_window->property("stepIds").toStringList();
        QCOMPARE(names.size(), StepCount);
        for (int i = 0; i < StepCount; ++i) {
            QVERIFY(welcometest::goTo(m_window, i));
            QVERIFY(
                welcometest::savePicture(m_window, names.at(i) + u'-' + QLatin1StringView(QTest::currentDataTag())));
        }
    }
};

QTEST_MAIN(TestWelcomeWindow)
#include "tst_welcomewindow.moc"
