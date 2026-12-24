#include "terminalwindowtest.h"

#include <QClipboard>
#include <QInputMethodEvent>
#include <QSignalSpy>
#include <QStyleHints>

/// What a user does in the window.
class TestTerminalWindow : public TerminalWindowTest
{
    Q_OBJECT

private Q_SLOTS:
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
        QCOMPARE(item(u"pastePreview"_s)->property("text").toString(),
                 "echo first\nrm -r important-folder\necho third");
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

    // What the question shows must not look harmless when the text is not.
    void pastePreviewIsHonest()
    {
        load();
        // Unlike a shell, cat does not ask for bracketed paste. Its answer
        // shows that the end of that mode has arrived as well.
        type(u"clear; cat"_s);
        QTRY_COMPARE(view()->session()->busyProgram(), "cat");
        type(u"ready"_s);
        QTRY_COMPARE(text().count("ready"), 2);
        view()->pasteText(u"ls"_s + QString(3000, u' ') + u"\nrm -r folder\n"_s, false);
        QTRY_VERIFY(isOpen("pasteDialog"));
        QCOMPARE(item(u"pastePreview"_s)->property("text").toString(), u"ls\n…"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!isOpen("pasteDialog"));
        view()->pasteText(u"echo \u202Eabc\necho"_s, false);
        QTRY_VERIFY(isOpen("pasteDialog"));
        QCOMPARE(item(u"pastePreview"_s)->property("text").toString(), u"echo \uFFFDabc\necho"_s);
        QTest::keyClick(m_window, Qt::Key_Escape);
    }

    // The question belongs to one tab. If that ends, the text goes nowhere.
    void pasteStaysInItsTab()
    {
        load();
        type(u"clear; cat"_s);
        QTRY_COMPARE(view()->session()->busyProgram(), "cat");
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(text().contains("@nexus:~"));
        type(u"cat; exit"_s);
        QTRY_COMPARE(view()->session()->busyProgram(), "cat");
        QGuiApplication::clipboard()->setText(u"dangerous\n"_s);
        view()->paste();
        QVERIFY(isOpen("pasteDialog"));
        view()->session()->screen().sendText(u"\x04"_s);
        QTRY_COMPARE(tabCount(), 1);
        QVERIFY(!isOpen("pasteDialog"));
        QTRY_VERIFY(view()->hasActiveFocus());
        QTest::qWait(50);
        QVERIFY(!text().contains("dangerous"));
    }

    // A tab that ends behind a dialog must not take the focus away from it.
    void tabEndsBehindDialog()
    {
        load();
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(text().contains("@nexus:~"));
        QTest::keyClick(m_window, Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(isOpen("preferences"));
        // The code of the last command is not a failure of the shell.
        type(u"false; exit"_s);
        QTRY_COMPARE(tabCount(), 1);
        QVERIFY(isOpen("preferences"));
        QVERIFY(!view()->hasActiveFocus());
        QTest::keyClick(m_window, Qt::Key_Escape);
        QVERIFY(!isOpen("preferences"));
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
        // The buttons glide over this place when a tab is added.
        QTRY_VERIFY(item(u"newTab"_s)->mapToScene(QPointF()).x() >
                    item(u"closeTab1"_s)->mapToScene(QPointF(item(u"closeTab1"_s)->width(), 0)).x());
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
        QVERIFY(item(u"notFound"_s) == nullptr);
        // The newest match is "entry 259", and it is in the middle of the view.
        const auto lineInMiddle = [this] {
            const TerminalScreen &screen = view()->session()->screen();
            const qreal top =
                view()->scrollPosition() * qreal(screen.endLine() - screen.firstLine()) + qreal(screen.firstLine());
            const qint64 line = std::lround(top + view()->rows() / 2.0);
            return terminal::textOf(screen, {{line, 0}, {line, screen.columns()}});
        };
        QTRY_COMPARE(lineInMiddle(), "entry 259");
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
        // Two buttons at once are two reports, and none stays pressed.
        QTest::mousePress(m_window, Qt::LeftButton, {}, cellPoint(4, 2));
        QTest::mousePress(m_window, Qt::RightButton, {}, cellPoint(4, 2));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, cellPoint(4, 2));
        QTest::mouseRelease(m_window, Qt::RightButton, {}, cellPoint(4, 2));
        QCOMPARE(bytes().sliced(QByteArray("\x1b[<0;5;3M\x1b[<0;5;3m").size()),
                 "\x1b[<0;5;3M\x1b[<2;5;3M\x1b[<0;5;3m\x1b[<2;5;3m");
        const QByteArray before = bytes();
        // Shift selects text instead.
        QTest::mousePress(m_window, Qt::LeftButton, Qt::ShiftModifier, cellPoint(0, 0));
        QTest::mouseMove(m_window, cellPoint(3, 0));
        QTest::mouseRelease(m_window, Qt::LeftButton, Qt::ShiftModifier, cellPoint(3, 0));
        QCOMPARE(bytes(), before);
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
        // The cursor stays where the prompt ends.
        QTRY_VERIFY(view()->session()->screen().cursor().x() >= int(qstrlen("@nexus:~$ ")));
        const auto cursorImage = [this] {
            const QPoint cursor = view()->session()->screen().cursor();
            const QPoint place = cellPoint(cursor.x(), cursor.y());
            return m_window->grabWindow().pixelColor(place);
        };
        const QColor steady = view()->accentColor();
        QTRY_VERIFY_WITH_TIMEOUT(cursorImage() == steady, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(cursorImage() != steady, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(cursorImage() == steady, 5000);
        view()->setReducedMotion(true);
        for (int i = 0; i < 10; ++i) {
            QTest::qWait(130);
            QCOMPARE(cursorImage(), steady);
        }
    }
};

QTEST_MAIN(TestTerminalWindow)
#include "tst_terminalwindow.moc"
