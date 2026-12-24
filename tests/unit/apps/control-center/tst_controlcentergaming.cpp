#include "controlcentertest.h"

#include <QClipboard>
#include <QGuiApplication>

/// The Gaming page in every state of its service.
class TestControlCenterGaming : public ControlCenterTest
{
    Q_OBJECT

private Q_SLOTS:
    void saysThatTheServiceIsMissing()
    {
        open("gaming");
        QVERIFY(item("gamingMissing") != nullptr);
        for (const char *name : {"gamingState", "gamingChecks", "gamingGraphics", "gamingOptions", "gamingLimits"}) {
            QVERIFY2(item(name) == nullptr, name);
        }
        picture("no-service");
    }

    void waitsForTheFirstCheck()
    {
        m_gaming.available = false;
        startServices();
        QTRY_COMPARE(text("gamingTitle"), u"Not checked yet"_s);
        QVERIFY(item("gamingMissing") == nullptr);
        QVERIFY(item("gamingChecks") == nullptr);
        QVERIFY(item("gamingInstall") == nullptr);
        picture("unchecked");
        press("gamingRecheck");
        QTRY_COMPARE(refreshes(), 1);
        onMock(&m_gaming, [this] { m_gaming.setAvailable(true); });
        QTRY_COMPARE(text("gamingTitle"), u"A few things are missing"_s);
        QVERIFY(item("gamingRecheck") == nullptr);
    }

    void tellsWhatIsMissing()
    {
        QVERIFY(text("gamingText").contains(u"Steam is not installed yet"_s));
        QCOMPARE(text("gamingInstall"), u"Install Steam and what is missing"_s);
        QVERIFY(item("gamingOpenSteam") == nullptr);
        QCOMPARE(text("check-overlay"), u"Install"_s);
        // Nothing to do, or nothing to be done here.
        QVERIFY(item("check-vulkan") == nullptr);
        QVERIFY(item("check-ntsync") == nullptr);
        QVERIFY(apptest::findByText(m_window, u"This could not be checked."_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"Driver: nvidia 580.126.09"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"Vulkan 1.4.335"_s) != nullptr);
    }

    void asksBeforeInstalling()
    {
        press("gamingInstall");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        const QString question = dialogText();
        QVERIFY(question.contains(u"libnvidia-gl-580:i386"_s));
        QVERIFY(question.contains(u"proprietary software by Valve"_s));
        QTRY_COMPARE(m_window->findChild<QQuickItem *>(u"gamingDialog"_s)->opacity(), 1.0);
        picture("dialog");
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(item("dialogConfirm") == nullptr);
        QCOMPARE(installs(), 0);

        // Nothing about Steam when it is there already.
        onMock(&m_gaming, [this] { m_gaming.missing = {u"mangohud"_s}; });
        press("check-overlay");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        QVERIFY(!dialogText().contains(u"Valve"_s));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(item("dialogConfirm") == nullptr);

        onMock(&m_gaming, [this] { m_gaming.missing.clear(); });
        press("gamingInstall");
        QTRY_COMPARE(text("gamingMessage"), u"There is nothing left to install."_s);
        onMock(&m_gaming, [this] { m_gaming.nextError = u"Busy"_s; });
        press("gamingInstall");
        QTRY_VERIFY(text("gamingMessage").contains(u"Something else is running"_s));
        QVERIFY(item("dialogConfirm") == nullptr);
        onMock(&m_gaming, [this] { m_gaming.missing = {u"steam-installer"_s}; });
    }

    void installsWhatIsMissing_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("message");
        QTest::addColumn<bool>("fault");
        QTest::newRow("refused") << u"NotAuthorized"_s << u"permission was not given"_s << false;
        QTest::newRow("fault") << u"Failed"_s << u"The installation did not work. details"_s << true;
        QTest::newRow("success") << QString() << u"The installation is finished."_s << false;
    }

    void installsWhatIsMissing()
    {
        QFETCH(const QString, error);
        QFETCH(const QString, message);
        QFETCH(const bool, fault);
        startInstallation();
        QTRY_VERIFY(apptest::findByText(m_window, u"Downloading packages · 40 %"_s) != nullptr);
        QVERIFY(item("gamingInstall") == nullptr);
        QVERIFY(!enabled("check-overlay"));
        QVERIFY(!enabled("refreshGaming"));
        QTRY_VERIFY(enabled("gamingCancel"));
        if (fault) {
            picture("installing");
        }
        // The last step cannot be stopped.
        onMock(&m_gaming, [this] { m_gaming.setJob(m_gaming.jobs.first()[u"id"_s].toString(), false); });
        QTRY_VERIFY(!enabled("gamingCancel"));
        onMock(&m_gaming, [&] {
            m_gaming.finish(error.isEmpty() ? QString() : u"io.github.davidgelmann.Nexus1.Error."_s + error);
        });
        QTRY_VERIFY(text("gamingMessage").contains(message));
        QCOMPARE(item("gamingMessage")->property("error").toBool(), fault);
        QTRY_VERIFY(enabled("gamingInstall"));
        QVERIFY(item("gamingProgress") == nullptr);
    }

    void installationIsRefusedAtOnce()
    {
        press("gamingInstall");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        onMock(&m_gaming, [this] { m_gaming.nextError = u"NotAuthorized"_s; });
        confirm();
        QTRY_VERIFY(text("gamingMessage").contains(u"permission was not given"_s));
        QTRY_VERIFY(enabled("gamingInstall"));
    }

    void cancels()
    {
        startInstallation();
        press("gamingCancel");
        QTRY_COMPARE(text("gamingMessage"), u"The installation was cancelled."_s);
        QVERIFY(!item("gamingMessage")->property("error").toBool());
        QTRY_VERIFY(enabled("gamingInstall"));
    }

    void followsAnInstallationFromElsewhere()
    {
        onMock(&m_gaming, [this] { m_gaming.startJob(); });
        QTRY_VERIFY(item("gamingProgress") != nullptr);
        QVERIFY(item("gamingInstall") == nullptr);
        onMock(&m_gaming, [this] { m_gaming.finish({}); });
        QTRY_VERIFY(item("gamingProgress") == nullptr);
        QTRY_VERIFY(enabled("gamingInstall"));
    }

    void namesObstacles()
    {
        onMock(&m_gaming, [this] {
            m_gaming.setChecks({
                MockGaming::check(u"graphics-driver"_s, u"advice"_s, u"install-driver"_s),
                MockGaming::check(u"vulkan"_s, u"problem"_s, u"update"_s),
                MockGaming::check(u"steam"_s, u"problem"_s, u"install"_s),
                MockGaming::check(u"vulkan-32bit"_s, u"problem"_s, u"restart"_s),
                MockGaming::check(u"quantum"_s, u"problem"_s, {}, u"The flux is low."_s),
            });
        });
        QTRY_COMPARE(text("gamingTitle"), u"Not possible yet"_s);
        QCOMPARE(text("gamingText"),
                 u"This has to be solved first: Vulkan, Vulkan for 32-bit games, The flux is low."_s);
        // An unknown check speaks for itself, once.
        QVERIFY(apptest::findByText(m_window, u"The flux is low."_s) != nullptr);
        QVERIFY(item("check-vulkan-32bit") == nullptr);
        QVERIFY(apptest::findByText(
                    m_window, u"Ready after a restart. Save your work, then restart from the power menu."_s) !=
                nullptr);
        picture("blocked");

        // It is not installed in the test's home.
        press("check-vulkan");
        QTRY_COMPARE(text("gamingMessage"), u"The Update Center is not installed."_s);
        press("check-graphics-driver");
        QCOMPARE(m_window->property("currentPage").toString(), u"hardware"_s);
        const int before = refreshes();
        open("gaming");
        QVERIFY(item("gamingMessage") == nullptr);
        // The driver can be there now.
        QTRY_COMPARE(refreshes(), before + 1);
    }

    void showsSoftwareRendering()
    {
        const QString name = u"io.github.davidgelmann.Nexus1"_s;
        QVERIFY(m_nexus.unregisterService(name));
        QTRY_VERIFY(item("gamingMissing") != nullptr);
        onMock(&m_gaming, [this] {
            m_gaming.graphics = {graphicsCard("", "llvmpipe (LLVM 21.1.8, 256 bits)", "", "", "1.4.335", true),
                                 graphicsCard("NVIDIA", "GeForce GT 710", "nouveau", "", "", false)};
        });
        QVERIFY(m_nexus.registerService(name));
        QTRY_VERIFY(apptest::findByText(m_window, u"llvmpipe (LLVM 21.1.8, 256 bits)"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"Drawn by the processor, not by a graphics card. This is far too "
                                              "slow for most games."_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"No Vulkan"_s) != nullptr);
        picture("software");
    }

    void installsNothingInALiveSession()
    {
        QQuickItem *page = item("gamingPage");
        QVERIFY(item("gamingLive") == nullptr);
        page->setProperty("live", true);
        QTRY_VERIFY(item("gamingLive") != nullptr);
        QVERIFY(item("gamingInstall") == nullptr);
        QVERIFY(item("check-steam") == nullptr);
        QVERIFY(item("check-graphics-driver") == nullptr);
        picture("live");
        page->setProperty("live", false);
        QTRY_VERIFY(item("gamingInstall") != nullptr);
    }

    void opensSteam()
    {
        onMock(&m_gaming, [this] {
            m_gaming.setSteam(true, u"steam"_s);
            m_gaming.setChecks({MockGaming::check(u"steam"_s, u"good"_s),
                                MockGaming::check(u"overlay"_s, u"advice"_s, u"install"_s)});
        });
        QTRY_VERIFY(text("gamingText").startsWith(u"Steam is installed."_s));
        QTRY_COMPARE(text("gamingInstall"), u"Install what is missing"_s);

        onMock(&m_gaming, [this] {
            m_gaming.setChecks(
                {MockGaming::check(u"steam"_s, u"good"_s), MockGaming::check(u"ntsync"_s, u"unknown"_s)});
        });
        QTRY_COMPARE(text("gamingTitle"), u"Not everything could be checked"_s);

        onMock(&m_gaming, [this] {
            MockList checks;
            for (const auto &id : {u"graphics-driver"_s, u"vulkan"_s, u"vulkan-32bit"_s, u"architecture-32bit"_s,
                                   u"steam"_s, u"controllers"_s, u"gamemode"_s, u"overlay"_s, u"ntsync"_s,
                                   u"memory-maps"_s}) {
                checks.append(MockGaming::check(id, u"good"_s));
            }
            m_gaming.setChecks(checks);
        });
        QTRY_COMPARE(text("gamingTitle"), u"Ready for games"_s);
        QVERIFY(item("gamingInstall") == nullptr);
        // Every check of the contract has words of its own.
        QVERIFY(apptest::findByText(m_window, u"A sentence of the service."_s) == nullptr);
        picture("ready");

        press("gamingOpenSteam");
        QCOMPARE(text("gamingMessage"), u"Steam was not found. Check again."_s);
        const QString started = m_home.path() + "/started"_L1;
        const QString program = m_home.path() + "/steam"_L1;
        QVERIFY(writeFixture(m_home.path(), u"steam"_s, "#!/bin/sh\n: > '" + QFile::encodeName(started) + "'\n"));
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFixture(m_home.path(), u"data/applications/steam.desktop"_s,
                             "[Desktop Entry]\nType=Application\nName=Steam\nExec=" + QFile::encodeName(program) +
                                 "\n"));
        // The list of programs is looked at again only after a moment.
        QTRY_VERIFY((apptest::click(item("gamingOpenSteam")), item("gamingMessage") == nullptr));
        QTRY_VERIFY(QFile::exists(started));
    }

    void checksAgain()
    {
        const int before = refreshes();
        press("refreshGaming");
        QTRY_COMPARE(refreshes(), before + 1);
        QVERIFY(item("gamingMessage") == nullptr);
        onMock(&m_gaming, [this] { m_gaming.nextError = u"Failed"_s; });
        press("refreshGaming");
        QTRY_VERIFY(text("gamingMessage").startsWith(u"The computer could not be checked again."_s));
        QMetaObject::invokeMethod(item("gamingMessage"), "dismissed");
    }

    void copiesLaunchOptions()
    {
        for (const auto &[name, line] : {std::pair{"optionsRun", u"nexus-game run -- %command%"_s},
                                         {"optionsOverlay", u"nexus-game run --overlay -- %command%"_s}}) {
            QQuickItem *button = item(name)->findChild<QQuickItem *>(u"copyButton"_s);
            QVERIFY(button != nullptr);
            // The keyboard alone is enough.
            button->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(m_window, Qt::Key_Return);
            QTRY_COMPARE(QGuiApplication::clipboard()->text(), line);
            QVERIFY(item(name)->property("copied").toBool());
        }
    }

private:
    int refreshes()
    {
        int count = 0;
        onMock(&m_gaming, [&] { count = m_gaming.refreshes; });
        return count;
    }

    int installs()
    {
        int count = 0;
        onMock(&m_gaming, [&] { count = m_gaming.installs; });
        return count;
    }

    QString dialogText()
    {
        return m_window->findChild<QQuickItem *>(u"gamingDialog"_s)->property("text").toString();
    }

    void startInstallation()
    {
        press("gamingInstall");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        confirm();
        QTRY_VERIFY(item("gamingProgress") != nullptr);
    }

    void picture(const char *state)
    {
        auto *theme = m_engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
        QVERIFY(theme != nullptr);
        constexpr int light = 1;
        constexpr int dark = 2;
        for (const auto &[value, mode] : {std::pair{light, "light"}, {dark, "dark"}}) {
            theme->setProperty("mode", value);
            constexpr int settle = 250;
            QTest::qWait(settle);
            QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                         QStringLiteral("control-center-gaming-%1-%2")
                                             .arg(QLatin1StringView(state), QLatin1StringView(mode))));
        }
    }
};

QTEST_MAIN(TestControlCenterGaming)
#include "tst_controlcentergaming.moc"
