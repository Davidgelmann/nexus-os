#include "launchrequest.h"
#include "terminalview.h"

#include "apptest.h"

#include <QClipboard>
#include <QInputMethodEvent>
#include <QSettings>
#include <QSignalSpy>
#include <QStyleHints>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{

// Draws a full page on the alternate screen, like less or vim.
constexpr auto PagerScript = R"sh(
printf '\033[?1049h\033[H\033[2J'
printf '\033[1mNEXUS(1)                      User commands                      NEXUS(1)\033[0m\r\n\r\n'
printf '\033[1mNAME\033[0m\r\n       nexus-terminal - use the command line\r\n\r\n'
printf '\033[1mSYNOPSIS\033[0m\r\n       \033[1mnexus-terminal\033[0m [\033[4mfolder\033[0m]\r\n\r\n'
printf '\033[1mTEXT\033[0m\r\n       '
printf '\033[3mitalic\033[0m \033[9mstrike\033[0m \033[4:3mcurly\033[0m \033[21mdouble\033[0m \033[7mreverse\033[0m\r\n       '
printf '日本語 한국어 e\314\201 🙂 ─┬─ ▁▂▃▄▅▆▇█ ░▒▓ https://example.org/a\r\n\r\n'
printf '\033[1mCOLOURS\033[0m\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[3%dm text \033[0m' $i; done; printf '\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[9%dm text \033[0m' $i; done; printf '\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[4%dm fill \033[0m' $i; done; printf '\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[97;10%dm fill \033[0m' $i; done; printf '\r\n       '
i=0; while [ $i -lt 48 ]; do printf '\033[48;2;%d;120;%dm \033[0m' $((i*5)) $((255-i*5)); i=$((i+1)); done
printf '\r\n       '
i=16; while [ $i -lt 64 ]; do printf '\033[48;5;%dm \033[0m' $i; i=$((i+1)); done
printf '\033[999;1H\033[7m Manual page nexus-terminal(1) line 1 \033[0m'
read answer
printf '\033[?1049l'
)sh";

} // namespace

/// The real window with real shells.
class TestTerminalWindow : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<apptest::TemporaryHome> m_home;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

    [[nodiscard]] QQuickItem *item(const QString &name) const { return apptest::findByName(m_window, name); }
    [[nodiscard]] TerminalView *view() const { return qobject_cast<TerminalView *>(item(u"view"_s)); }
    [[nodiscard]] QString text() const
    {
        const TerminalScreen &screen = view()->session()->screen();
        return terminal::textOf(screen, {{screen.firstLine(), 0}, {screen.endLine(), 0}});
    }
    [[nodiscard]] QObject *dialog(const char *name) const
    {
        return m_window->findChild<QObject *>(QString::fromLatin1(name));
    }
    [[nodiscard]] bool isOpen(const char *name) const { return dialog(name)->property("open").toBool(); }
    [[nodiscard]] int tabCount() const { return item(u"tabBar"_s)->property("tabCount").toInt(); }
    [[nodiscard]] QPoint cellPoint(int column, int row) const
    {
        const QSizeF cell = view()->cellSize();
        return view()->mapToScene(QPointF((column + 0.3) * cell.width(), (row + 0.5) * cell.height())).toPoint();
    }
    void type(const QString &command) const { view()->session()->screen().sendText(command + u'\r'); }
    void picture(const QString &name) const
    {
        QTest::qWait(500);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"terminal-"_s + name));
    }
    static void setMode(const QString &mode)
    {
        QSettings settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                               u"/nexus-os/nexus-shell.conf"_s,
                           QSettings::IniFormat);
        settings.setValue("appearance/colorMode", mode);
    }

    void load(const QStringList &arguments = {})
    {
        LaunchRequest::instance().set({}, arguments, m_home->path());
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_window = apptest::loadWindow(*m_engine, "Nexus.Terminal");
        QVERIFY(m_window != nullptr);
        QTRY_VERIFY(view() != nullptr);
        if (arguments.isEmpty()) {
            QTRY_VERIFY(text().contains("@nexus"));
        }
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_home = std::make_unique<apptest::TemporaryHome>();
        qputenv("SHELL", "/bin/bash");
        QFile profile(m_home->path() + u"/.bashrc"_s);
        QVERIFY(profile.open(QIODevice::WriteOnly));
        profile.write(
            "PS1='\\[\\e]0;\\u@nexus: \\w\\a\\e[1;32m\\]\\u@nexus\\[\\e[0m\\]:\\[\\e[1;34m\\]\\w\\[\\e[0m\\]\\$ '\n"
            "alias ls='ls --color=auto'\n");
        profile.close();
        QFile pager(m_home->path() + u"/page.sh"_s);
        QVERIFY(pager.open(QIODevice::WriteOnly));
        pager.write(PagerScript);
    }

    void cleanup()
    {
        m_engine.reset();
        m_window = nullptr;
        QFile::remove(m_home->path() + u"/config/nexus-os/NexusTerminal.conf"_s);
    }

    void typeAndRead()
    {
        load();
        QVERIFY(view()->hasActiveFocus());
        QTRY_VERIFY(m_window->title().contains("@nexus: ~"));
        for (const char character : QByteArrayLiteral("echo $((6*7)) x")) {
            if (character != '\0') {
                QTest::keyClick(m_window, character);
            }
        }
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(text().contains("\n42 x\n"));
        // Belongs to the shell here, although it closes other applications.
        QTest::keyClick(m_window, Qt::Key_Q, Qt::ControlModifier);
        QTest::qWait(50);
        QVERIFY(m_window->isVisible());

        QInputMethodEvent preedit(u"nihon"_s, {});
        QCoreApplication::sendEvent(view(), &preedit);
        QVERIFY(!text().contains("nihon"));
        QInputMethodEvent commit;
        commit.setCommitString(u"日本"_s);
        QCoreApplication::sendEvent(view(), &commit);
        QTRY_VERIFY(text().contains(u"日本"_s));
    }

    void selection()
    {
        load();
        type(u"clear; echo 'alpha beta-gamma delta'"_s);
        QTRY_VERIFY(text().startsWith("alpha beta-gamma delta\n"));
        QTest::mousePress(m_window, Qt::LeftButton, {}, cellPoint(0, 0));
        QTest::mouseMove(m_window, cellPoint(3, 0));
        QTest::mouseMove(m_window, cellPoint(5, 0));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, cellPoint(5, 0));
        QCOMPARE(view()->selectedText(), "alpha");
        QTest::keyClick(m_window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), "alpha");
        // Shift and a click make it longer.
        QTest::mouseClick(m_window, Qt::LeftButton, Qt::ShiftModifier, cellPoint(10, 0));
        QCOMPARE(view()->selectedText(), "alpha beta");

        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
        QTest::mouseDClick(m_window, Qt::LeftButton, {}, cellPoint(8, 0));
        QCOMPARE(view()->selectedText(), "beta-gamma");
        QTest::mouseClick(m_window, Qt::LeftButton, {}, cellPoint(8, 0));
        QCOMPARE(view()->selectedText(), "alpha beta-gamma delta");
        picture(u"selection"_s);
        // Text that changes is no longer selected.
        type(u"clear"_s);
        QTRY_VERIFY(!view()->hasSelection());
    }

    void paste()
    {
        load();
        type(u"clear; cat"_s);
        QTRY_COMPARE(view()->session()->busyProgram(), "cat");
        QGuiApplication::clipboard()->setText(u"one\x1b[31m line"_s);
        QTest::keyClick(m_window, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(text().contains("one[31m line"));

        QGuiApplication::clipboard()->setText(u"echo first\nrm -r important-folder\necho third\n"_s);
        QTest::keyClick(m_window, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(isOpen("pasteDialog"));
        QCOMPARE(item(u"pastePreview"_s)->property("text").toString(), QGuiApplication::clipboard()->text());
        picture(u"paste"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!isOpen("pasteDialog"));
        QTest::qWait(50);
        QVERIFY(!text().contains("first"));

        QTest::keyClick(m_window, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(item(u"dialogConfirm"_s) != nullptr);
        // Return does not confirm it, so nobody pastes by accident.
        QVERIFY(item(u"dialogCancel"_s)->hasActiveFocus());
        apptest::click(item(u"dialogConfirm"_s));
        QTRY_VERIFY(text().count("echo third") == 2);
        QTRY_VERIFY(view()->hasActiveFocus());
    }

    void bracketedPasteDoesNotAsk()
    {
        load();
        type(u"printf '\\033[?2004h'; cat > /dev/null"_s);
        QTRY_VERIFY(view()->session()->screen().bracketedPaste());
        QTRY_VERIFY(!view()->session()->busyProgram().isEmpty());
        const QSignalSpy sent(&view()->session()->screen(), &TerminalScreen::output);
        QGuiApplication::clipboard()->setText(u"a\nb"_s);
        view()->paste();
        QVERIFY(!isOpen("pasteDialog"));
        QCOMPARE(sent.size(), 3);
        QCOMPARE(sent.at(1).constFirst().toByteArray(), "a\rb");
    }

    void tabs()
    {
        load();
        type(u"cd /usr/share"_s);
        QTRY_VERIFY(m_window->title().contains("/usr/share"));
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(tabCount(), 2);
        // The new shell starts in the same folder.
        QTRY_VERIFY(m_window->title().contains("/usr/share"));
        QTRY_VERIFY(view()->hasActiveFocus());
        type(u"cd /etc"_s);
        QTRY_VERIFY(m_window->title().contains("/etc"));
        QTest::keyClick(m_window, Qt::Key_PageUp, Qt::ControlModifier);
        QTRY_VERIFY(m_window->title().contains("/usr/share"));
        QTest::keyClick(m_window, Qt::Key_PageUp, Qt::ControlModifier);
        QTRY_VERIFY(m_window->title().contains("/etc"));

        // The shell ends, its tab closes and the window stays.
        QTRY_VERIFY(view()->hasActiveFocus());
        type(u"exit"_s);
        QTRY_COMPARE(tabCount(), 1);
        QTRY_VERIFY(m_window->title().contains("/usr/share"));
        QVERIFY(m_window->isVisible());
        QTest::keyClick(m_window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(!m_window->isVisible());
    }

    void closingAsks()
    {
        load();
        apptest::click(item(u"newTab"_s));
        QCOMPARE(tabCount(), 2);
        QTRY_VERIFY(text().contains("@nexus"));
        type(u"sleep 100"_s);
        QTRY_COMPARE(view()->session()->busyProgram(), "sleep");
        apptest::click(item(u"closeTab1"_s));
        QVERIFY(isOpen("closeDialog"));
        QVERIFY(dialog("closeDialog")->property("text").toString().contains("sleep"));
        picture(u"close"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QCOMPARE(tabCount(), 2);

        m_window->close();
        QVERIFY(m_window->isVisible());
        QVERIFY(isOpen("closeDialog"));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTest::qWait(300);

        apptest::click(item(u"closeTab1"_s));
        QTRY_VERIFY(item(u"dialogConfirm"_s) != nullptr);
        apptest::click(item(u"dialogConfirm"_s));
        QTRY_COMPARE(tabCount(), 1);
        m_window->close();
        QVERIFY(!m_window->isVisible());
    }

    void failureStays()
    {
        load({u"sh"_s, u"-c"_s, u"echo working; exit 3"_s});
        QTRY_VERIFY(item(u"failure"_s) != nullptr);
        QCOMPARE(item(u"failure"_s)->property("text").toString(), "sh ended with exit code 3.");
        QTRY_VERIFY(text().contains("working"));
        picture(u"failure"_s);
        apptest::click(item(u"startAgain"_s));
        QTRY_VERIFY(text().count("working") == 2);
        QTRY_VERIFY(item(u"failure"_s) != nullptr);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(!m_window->isVisible());
    }

    void fontSizeAndPreferences()
    {
        load();
        const int columns = view()->columns();
        QTest::keyClick(m_window, Qt::Key_Plus, Qt::ControlModifier);
        QTest::keyClick(m_window, Qt::Key_Plus, Qt::ControlModifier);
        QCOMPARE(view()->fontSize(), 16);
        QVERIFY(view()->columns() < columns);
        QTest::keyClick(m_window, Qt::Key_Minus, Qt::ControlModifier);
        QCOMPARE(view()->fontSize(), 15);
        QTest::keyClick(m_window, Qt::Key_0, Qt::ControlModifier);
        QCOMPARE(view()->fontSize(), 14);
        QCOMPARE(view()->columns(), columns);

        QTest::keyClick(m_window, Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(isOpen("preferences"));
        picture(u"preferences"_s);
        QTRY_VERIFY(item(u"fontSize"_s) != nullptr);
        item(u"fontSize"_s)->forceActiveFocus();
        QTest::keyClick(m_window, Qt::Key_Right);
        QCOMPARE(view()->fontSize(), 15);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!isOpen("preferences"));
        QTRY_COMPARE(QSettings(u"nexus-os"_s, u"NexusTerminal"_s).value("fontSize").toInt(), 15);
    }

    void scrollAndFind()
    {
        load();
        type(u"clear; for i in $(seq 1 500); do echo entry $i; done"_s);
        QTRY_VERIFY(text().contains("entry 500\n"));
        QVERIFY(view()->atEnd());
        QTest::keyClick(m_window, Qt::Key_PageUp, Qt::ShiftModifier);
        QTRY_VERIFY(!view()->atEnd());
        QTRY_VERIFY(item(u"scrollToEnd"_s) != nullptr);
        QWheelEvent wheel(cellPoint(5, 5), m_window->mapToGlobal(cellPoint(5, 5)), {}, {0, 240}, {}, {},
                          Qt::NoScrollPhase, false);
        const qreal before = view()->scrollPosition();
        QCoreApplication::sendEvent(m_window, &wheel);
        QTRY_VERIFY(view()->scrollPosition() < before);
        // Typing goes back to the shell.
        QTest::keyClick(m_window, 'x');
        QVERIFY(view()->atEnd());

        QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(item(u"findField"_s) != nullptr);
        QVERIFY(item(u"findField"_s)->hasActiveFocus());
        for (const char character : QByteArrayLiteral("Entry 25")) {
            if (character != '\0') {
                QTest::keyClick(m_window, character);
            }
        }
        QCOMPARE(view()->searchText(), "Entry 25");
        QTRY_VERIFY(!view()->atEnd());
        QVERIFY(item(u"notFound"_s) == nullptr);
        picture(u"find"_s);
        QTest::keyClick(m_window, 'x');
        QTRY_VERIFY(item(u"notFound"_s) != nullptr);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QCOMPARE(view()->searchText(), QString());
        QTRY_VERIFY(view()->hasActiveFocus());
    }

    void mouseReporting()
    {
        load();
        type(u"clear; printf '\\033[?1000h\\033[?1006h'; cat > /dev/null"_s);
        QTRY_COMPARE(view()->session()->screen().mouseMode(), TerminalScreen::MouseMode::Click);
        QTRY_VERIFY(!view()->session()->busyProgram().isEmpty());
        const QSignalSpy sent(&view()->session()->screen(), &TerminalScreen::output);
        const auto bytes = [&sent] {
            QByteArray all;
            for (const QList<QVariant> &signal : sent) {
                all += signal.constFirst().toByteArray();
            }
            return all;
        };
        QTest::mouseClick(m_window, Qt::LeftButton, {}, cellPoint(4, 2));
        QCOMPARE(bytes(), "\x1b[<0;5;3M\x1b[<0;5;3m");
        // Shift selects text instead.
        QTest::mousePress(m_window, Qt::LeftButton, Qt::ShiftModifier, cellPoint(0, 0));
        QTest::mouseMove(m_window, cellPoint(3, 0));
        QTest::mouseRelease(m_window, Qt::LeftButton, Qt::ShiftModifier, cellPoint(3, 0));
        QCOMPARE(bytes(), "\x1b[<0;5;3M\x1b[<0;5;3m");
    }

    void linkNeedsControl()
    {
        load();
        type(u"clear; echo see https://nexus.invalid/page now"_s);
        QTRY_VERIFY(text().startsWith("see https://nexus.invalid/page now\n"));
        const QSignalSpy activated(view(), &TerminalView::linkActivated);
        QTest::mouseMove(m_window, cellPoint(10, 0));
        QTest::mouseClick(m_window, Qt::LeftButton, {}, cellPoint(10, 0));
        QCOMPARE(activated.size(), 0);
        QTest::keyPress(m_window, Qt::Key_Control);
        QCOMPARE(view()->hoveredLink(), QUrl(u"https://nexus.invalid/page"_s));
        QCOMPARE(view()->cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseClick(m_window, Qt::LeftButton, Qt::ControlModifier, cellPoint(10, 0));
        QCOMPARE(activated.size(), 1);
        QTest::keyRelease(m_window, Qt::Key_Control);
        QVERIFY(view()->hoveredLink().isEmpty());
        // This host does not exist, and the window says so.
        QTRY_VERIFY_WITH_TIMEOUT(apptest::findItem(m_window->contentItem(),
                                                   [](QQuickItem *candidate) {
                                                       return candidate->property("text").toString().contains(
                                                           "nexus.invalid");
                                                   }) != nullptr,
                                 10000);

        QTest::mouseClick(m_window, Qt::RightButton, {}, cellPoint(10, 0));
        QVERIFY(isOpen("contextMenu"));
        picture(u"context-menu"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!isOpen("contextMenu"));
    }

    // Only the rows that changed are painted. The result must be the same as
    // painting all of them.
    void partialPainting()
    {
        load();
        view()->setReducedMotion(true);
        type(u"clear; ls -l /usr/bin | head -100"_s);
        QTRY_VERIFY(text().count(u'\n') > 90);
        type(u"sh ~/page.sh"_s);
        QTRY_VERIFY(text().contains("Manual page"));
        QTest::qWait(200);
        const QImage partial = m_window->grabWindow();
        view()->setDark(view()->dark());
        QCOMPARE(m_window->grabWindow(), partial);
    }

    void cursorBlinksUnlessMotionIsReduced()
    {
        load();
        QTRY_VERIFY(view()->hasActiveFocus());
        QTest::qWait(100);
        const auto cursorImage = [this] {
            const QPoint cursor = view()->session()->screen().cursor();
            const QPoint place = cellPoint(cursor.x(), cursor.y());
            return m_window->grabWindow().pixelColor(place);
        };
        const QColor first = cursorImage();
        QTRY_VERIFY_WITH_TIMEOUT(cursorImage() != first, 2000);
        view()->setReducedMotion(true);
        const QColor steady = cursorImage();
        for (int i = 0; i < 10; ++i) {
            QTest::qWait(130);
            QCOMPARE(cursorImage(), steady);
        }
    }

    void pictures_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QSize>("size");
        QTest::newRow("light") << u"Light"_s << QSize(1080, 720);
        QTest::newRow("dark") << u"Dark"_s << QSize(1080, 720);
        QTest::newRow("light-narrow") << u"Light"_s << QSize(480, 720);
        QTest::newRow("dark-narrow") << u"Dark"_s << QSize(480, 720);
    }

    void pictures()
    {
        QFETCH(QString, mode);
        QFETCH(QSize, size);
        setMode(mode);
        load();
        m_window->resize(size);
        const QString name = QString::fromLatin1(QTest::currentDataTag());
        type(u"clear; ls -l /etc | head -8; ls /etc /dev; printf '\\e[31merror:\\e[0m not found\\n'"_s);
        QTRY_VERIFY(text().contains("not found\n"));
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(m_window->title().contains("@nexus"));
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::qWait(300);
        QTest::keyClick(m_window, Qt::Key_PageDown, Qt::ControlModifier);
        picture(name + u"-ls"_s);
        type(u"sh ~/page.sh"_s);
        QTRY_VERIFY(view()->session()->screen().alternateScreen());
        picture(name + u"-page"_s);
        if (size.width() < 600) {
            QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
            picture(name + u"-find"_s);
            QTest::keyClick(m_window, Qt::Key_Escape);
            QTest::keyClick(m_window, Qt::Key_Comma, Qt::ControlModifier);
            picture(name + u"-preferences"_s);
        } else {
            apptest::click(item(u"mainMenu"_s));
            picture(name + u"-menu"_s);
        }
        setMode(u"System"_s);
    }
};

QTEST_MAIN(TestTerminalWindow)
#include "tst_terminalwindow.moc"
