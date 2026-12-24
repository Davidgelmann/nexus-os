#include "colorpalette.h"
#include "pastefilter.h"
#include "startplan.h"
#include "terminalscreen.h"
#include "terminalsettings.h"
#include "terminaltext.h"

#include "apptest.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSignalSpy>

#include <memory>

using namespace Qt::StringLiterals;
using terminal::CellColor;
using terminal::Position;
using terminal::Range;

namespace
{

class Screen : public TerminalScreen
{
public:
    Screen(int rows, int columns)
        : TerminalScreen(rows, columns)
    {
        connect(this, &TerminalScreen::output, this, [this](const QByteArray &bytes) { sent += bytes; });
    }
    void show(const QByteArray &bytes)
    {
        feed(bytes);
        flush();
    }
    [[nodiscard]] QString text(qint64 number) const
    {
        return terminal::textOf(*this, {{number, 0}, {number, columns()}});
    }
    [[nodiscard]] QString row(int number) const { return text(screenTop() + number); }
    [[nodiscard]] const terminal::Cell &cell(int row, int column) const
    {
        return line(screenTop() + row).cells.at(std::size_t(column));
    }
    QByteArray takeSent() { return std::exchange(sent, {}); }

    QByteArray sent;
};

} // namespace

/// Escape sequences, scrollback, text, keys and the filters for text from
/// outside, all without a window.
class TestTerminalScreen : public QObject
{
    Q_OBJECT

private:
    const apptest::TemporaryHome m_home;

private Q_SLOTS:
    void attributesAndColors()
    {
        Screen screen(5, 40);
        screen.show("\x1b[1;3;4;9mA\x1b[0;7mB\x1b[0;31;44mC\x1b[38;5;208mD\x1b[38;2;1;2;3mE\x1b[0;4:3mF\x1b[0mG");
        QCOMPARE(screen.row(0), "ABCDEFG");
        QCOMPARE(int(screen.cell(0, 0).flags),
                 int(terminal::Bold | terminal::Italic | terminal::UnderlineSingle | terminal::Strike));
        QCOMPARE(int(screen.cell(0, 1).flags), int(terminal::Reverse));
        QCOMPARE(screen.cell(0, 2).text, (CellColor{CellColor::Kind::Indexed, 1, 0, 0}));
        QCOMPARE(screen.cell(0, 2).fill, (CellColor{CellColor::Kind::Indexed, 4, 0, 0}));
        QCOMPARE(screen.cell(0, 3).text, (CellColor{CellColor::Kind::Indexed, 208, 0, 0}));
        QCOMPARE(screen.cell(0, 4).text, (CellColor{CellColor::Kind::Rgb, 1, 2, 3}));
        QCOMPARE(int(screen.cell(0, 5).flags), int(terminal::UnderlineCurly));
        QCOMPARE(screen.cell(0, 6), (terminal::Cell{.character = U'G', .text = {}, .fill = {}}));
    }

    void cursorAndErase()
    {
        Screen screen(5, 40);
        screen.show("one\r\ntwo\r\nthree\x1b[2;2H\x1b[Kx\x1b[1;1H");
        QCOMPARE(screen.row(0), "one");
        QCOMPARE(screen.row(1), "tx");
        QCOMPARE(screen.row(2), "three");
        QCOMPARE(screen.cursor(), QPoint(0, 0));
        screen.show("\x1b[?25l");
        QVERIFY(!screen.cursorVisible());
        QCOMPARE(screen.cursorShape(), TerminalScreen::CursorShape::Default);
        screen.show("\x1b[6 q");
        QCOMPARE(screen.cursorShape(), TerminalScreen::CursorShape::Bar);
        QVERIFY(!screen.cursorBlinks());
        screen.show("\x1b[0 q");
        QCOMPARE(screen.cursorShape(), TerminalScreen::CursorShape::Default);
        // less and vim leave with this. The user's shape must come back.
        screen.show("\x1b[?12l\x1b[?25h");
        QCOMPARE(screen.cursorShape(), TerminalScreen::CursorShape::Default);
        screen.show("\x1b[2 q");
        QCOMPARE(screen.cursorShape(), TerminalScreen::CursorShape::Block);
        QVERIFY(!screen.cursorBlinks());
    }

    void resetModes()
    {
        Screen screen(5, 40);
        screen.show("before\x1b[?1049h\x1b[?1h\x1b[?1003h\x1b[?2004h\x1b[?1004h\x1b[?25l\x1b[31m\x1b]2;old\x07"
                    "full");
        // It ended in the middle of a title.
        screen.show("\x1b]2;unfinished");
        screen.resetModes();
        QVERIFY(!screen.alternateScreen());
        QVERIFY(screen.cursorVisible());
        QVERIFY(!screen.bracketedPaste());
        QCOMPARE(screen.mouseMode(), TerminalScreen::MouseMode::None);
        QCOMPARE(screen.title(), QString());
        screen.sendFocus(true);
        screen.sendKey(Qt::Key_Up, {}, {});
        QCOMPARE(screen.sent, "\x1b[A");
        screen.show("next");
        QCOMPARE(screen.row(0), "before");
        QCOMPARE(screen.row(1), "next");
        QCOMPARE(screen.cell(1, 0).text, CellColor());
    }

    void scrollback()
    {
        Screen screen(4, 20);
        screen.setScrollbackLimit(50);
        for (int i = 0; i < 100; ++i) {
            screen.show("line " + QByteArray::number(i) + "\r\n");
        }
        // 97 lines scrolled off, 50 of them are kept.
        QCOMPARE(screen.screenTop(), 97);
        QCOMPARE(screen.firstLine(), 47);
        QCOMPARE(screen.text(47), "line 47");
        QCOMPARE(screen.text(96), "line 96");
        QCOMPARE(screen.text(46), QString());
        QCOMPARE(screen.row(0), "line 97");
        screen.setScrollbackLimit(10);
        QCOMPARE(screen.firstLine(), 87);
        screen.show("\x1b[3J");
        QCOMPARE(screen.firstLine(), screen.screenTop());
        QCOMPARE(screen.row(0), "line 97");
    }

    // Lines can be long and full of marks, so their number alone is no limit.
    void scrollbackMemory()
    {
        constexpr std::size_t limit = std::size_t{200} * 1024;
        Screen screen(4, 200);
        screen.setScrollbackLimit(100000, limit);
        const QByteArray cell = "e\u0301\u0302\u0303\u0304\u0305";
        for (int i = 0; i < 100; ++i) {
            screen.show("\r\n" + cell.repeated(200));
        }
        QVERIFY(screen.scrollbackBytes() <= limit);
        QVERIFY(screen.firstLine() > 0);
        QVERIFY(screen.firstLine() < screen.screenTop());
        // The sum stays right when lines come back or go away.
        screen.resize(8, 200);
        std::size_t bytes = 0;
        for (qint64 number = screen.firstLine(); number < screen.screenTop(); ++number) {
            bytes += screen.line(number).memory();
        }
        QCOMPARE(screen.scrollbackBytes(), bytes);
        screen.show("\x1b[3J");
        QCOMPARE(screen.scrollbackBytes(), std::size_t(0));
    }

    void resizeKeepsText()
    {
        Screen screen(6, 20);
        screen.show("a\r\nb\r\n\x1b[31mc\x1b[0m\r\nd\r\ne\r\nf");
        screen.resize(3, 20);
        QCOMPARE(screen.rows(), 3);
        QCOMPARE(screen.row(2), "f");
        QCOMPARE(screen.text(0), "a");
        QCOMPARE(screen.screenTop(), 3);
        QCOMPARE(screen.cursor(), QPoint(1, 2));
        screen.resize(6, 30);
        QCOMPARE(screen.screenTop(), 0);
        QCOMPARE(screen.row(0), "a");
        QCOMPARE(screen.cell(2, 0).text, (CellColor{CellColor::Kind::Indexed, 1, 0, 0}));
        QCOMPARE(screen.row(5), "f");
        // Sizes that make no sense are limited.
        screen.resize(0, 100000);
        QCOMPARE(screen.rows(), TerminalScreen::MinimumRows);
        QCOMPARE(screen.columns(), TerminalScreen::MaximumColumns);
    }

    void alternateScreen()
    {
        Screen screen(3, 20);
        screen.show("1\r\n2\r\n3\r\n4");
        const qint64 top = screen.screenTop();
        screen.show("\x1b[?1049h\x1b[H\x1b[2Jfull\r\n\r\n\r\n\r\nscreen");
        QVERIFY(screen.alternateScreen());
        QCOMPARE(screen.screenTop(), top);
        QCOMPARE(screen.row(2), "screen");
        screen.show("\x1b[?1049l");
        QVERIFY(!screen.alternateScreen());
        QCOMPARE(screen.row(2), "4");
    }

    void wideAndCombining()
    {
        Screen screen(3, 20);
        screen.show(u"日本e\u0301x🙂!"_s.toUtf8());
        QCOMPARE(screen.row(0), u"日本e\u0301x🙂!"_s);
        QVERIFY((screen.cell(0, 0).flags & terminal::Wide) != 0);
        QVERIFY((screen.cell(0, 1).flags & terminal::WideTail) != 0);
        QCOMPARE(screen.line(0).cellText(4), u"e\u0301"_s);
        QCOMPARE(screen.cursor(), QPoint(9, 0));
        // Also after a trip through the scrollback.
        screen.show("\r\n\r\n\r\n");
        QCOMPARE(screen.text(0), u"日本e\u0301x🙂!"_s);
        screen.resize(4, 20);
        QCOMPARE(screen.row(0), u"日本e\u0301x🙂!"_s);
        screen.resize(10, 20);
        // A wide character that does not fit goes to the next line as a whole.
        screen.show(u"\x1b[H\x1b[2J1234567890123456789日x"_s.toUtf8());
        QCOMPARE(screen.row(0), "1234567890123456789");
        QCOMPARE(terminal::textOf(screen, terminal::lineAt(screen, {screen.screenTop(), 3})),
                 u"1234567890123456789日x"_s);
    }

    void selectionText()
    {
        Screen screen(3, 10);
        screen.show("abc def   \r\n0123456789ABCDE\r\nend");
        // The first line scrolled away, and the second one takes two rows.
        QCOMPARE(terminal::textOf(screen, {{0, 0}, {3, 10}}), "abc def\n0123456789ABCDE\nend");
        QCOMPARE(terminal::textOf(screen, {{0, 4}, {1, 2}}), "def\n01");
        QCOMPARE(terminal::wordAt(screen, {0, 5}), (Range{{0, 4}, {0, 7}}));
        QCOMPARE(terminal::textOf(screen, terminal::wordAt(screen, {2, 1})), "0123456789ABCDE");
        // Still one line when both rows are in the scrollback.
        screen.show("\r\n\r\n\r\n\r\n");
        QCOMPARE(terminal::textOf(screen, terminal::lineAt(screen, {2, 0})), "0123456789ABCDE");
    }

    void links_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("column");
        QTest::addColumn<QString>("url");
        QTest::newRow("plain") << u"see https://example.org/a?b=1#c now"_s << 10 << u"https://example.org/a?b=1#c"_s;
        QTest::newRow("sentence") << u"(http://example.org/x)."_s << 5 << u"http://example.org/x"_s;
        QTest::newRow("brackets") << u"http://example.org/x_(y)"_s << 5 << u"http://example.org/x_(y)"_s;
        QTest::newRow("beside") << u"see https://example.org"_s << 1 << QString();
        QTest::newRow("full stop") << u"https://example.org."_s << 19 << QString();
        QTest::newRow("other scheme") << u"file:///etc/passwd javascript:x"_s << 5 << QString();
        QTest::newRow("no host") << u"https:///x"_s << 2 << QString();
    }

    void links()
    {
        QFETCH(QString, text);
        QFETCH(int, column);
        QFETCH(QString, url);
        Screen screen(5, 60);
        screen.show(text.toUtf8());
        const auto link = terminal::linkAt(screen, {0, column});
        QCOMPARE(link ? link.value_or(terminal::Link{}).url.toString() : QString(), url);
    }

    void wrappedLink()
    {
        Screen screen(5, 20);
        screen.show("https://example.org/a/long/path next");
        const auto link = terminal::linkAt(screen, {1, 3});
        QVERIFY(link.has_value());
        QCOMPARE(link.value_or(terminal::Link{}).url.toString(), "https://example.org/a/long/path");
        QCOMPARE(link.value_or(terminal::Link{}).range, (Range{{0, 0}, {1, 11}}));
    }

    void find()
    {
        Screen screen(4, 20);
        for (int i = 0; i < 30; ++i) {
            screen.show(i % 10 == 5 ? "An Error, error\r\n" : "fine\r\n");
        }
        const Position end{screen.endLine(), 0};
        auto match = terminal::findNext(screen, u"error"_s, end, true);
        QVERIFY(match.has_value());
        QCOMPARE(match.value_or(Range{}).start, (Position{25, 10}));
        match = terminal::findNext(screen, u"error"_s, match.value_or(Range{}).start, true);
        QCOMPARE(match.value_or(Range{}).start, (Position{25, 3}));
        match = terminal::findNext(screen, u"error"_s, match.value_or(Range{}).start, true);
        QCOMPARE(match.value_or(Range{}).start, (Position{15, 10}));
        match = terminal::findNext(screen, u"error"_s, match.value_or(Range{}).end, false);
        QCOMPARE(match.value_or(Range{}).start, (Position{25, 3}));
        QVERIFY(!terminal::findNext(screen, u"nothing"_s, end, true));
        QCOMPARE(terminal::findAll(screen, u"ERROR"_s, 0, 29).size(), 6U);
    }

    void keys_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QByteArray>("bytes");
        const Qt::KeyboardModifiers none;
        QTest::newRow("a") << int(Qt::Key_A) << none << u"a"_s << QByteArray("a");
        QTest::newRow("umlaut") << 0xe4 << none << u"ä"_s << QByteArray("\xc3\xa4");
        QTest::newRow("Return") << int(Qt::Key_Return) << none << u"\r"_s << QByteArray("\r");
        QTest::newRow("Shift+Return") << int(Qt::Key_Return) << Qt::KeyboardModifiers(Qt::ShiftModifier) << u"\r"_s
                                      << QByteArray("\r");
        QTest::newRow("Backspace") << int(Qt::Key_Backspace) << none << u"\b"_s << QByteArray("\x7f");
        QTest::newRow("Ctrl+Backspace") << int(Qt::Key_Backspace) << Qt::KeyboardModifiers(Qt::ControlModifier)
                                        << u"\b"_s << QByteArray("\b");
        QTest::newRow("Shift+Tab") << int(Qt::Key_Backtab) << Qt::KeyboardModifiers(Qt::ShiftModifier) << QString()
                                   << QByteArray("\x1b[Z");
        QTest::newRow("Up") << int(Qt::Key_Up) << none << QString() << QByteArray("\x1b[A");
        QTest::newRow("Ctrl+Left") << int(Qt::Key_Left) << Qt::KeyboardModifiers(Qt::ControlModifier) << QString()
                                   << QByteArray("\x1b[1;5D");
        QTest::newRow("Delete") << int(Qt::Key_Delete) << none << QString() << QByteArray("\x1b[3~");
        QTest::newRow("F1") << int(Qt::Key_F1) << none << QString() << QByteArray("\x1bOP");
        QTest::newRow("F12") << int(Qt::Key_F12) << none << QString() << QByteArray("\x1b[24~");
        QTest::newRow("Ctrl+C") << int(Qt::Key_C) << Qt::KeyboardModifiers(Qt::ControlModifier) << u"\x03"_s
                                << QByteArray("\x03");
        QTest::newRow("Ctrl+J") << int(Qt::Key_J) << Qt::KeyboardModifiers(Qt::ControlModifier) << u"\n"_s
                                << QByteArray("\n");
        QTest::newRow("Ctrl+[") << int(Qt::Key_BracketLeft) << Qt::KeyboardModifiers(Qt::ControlModifier) << u"\x1b"_s
                                << QByteArray("\x1b");
        QTest::newRow("Ctrl+Space") << int(Qt::Key_Space) << Qt::KeyboardModifiers(Qt::ControlModifier) << u" "_s
                                    << QByteArray(1, '\0');
        QTest::newRow("Ctrl+Cyrillic") << 0x0421 << Qt::KeyboardModifiers(Qt::ControlModifier) << u"\x03"_s
                                       << QByteArray("\x03");
        QTest::newRow("Alt+b") << int(Qt::Key_B) << Qt::KeyboardModifiers(Qt::AltModifier) << u"b"_s
                               << QByteArray("\x1b"
                                             "b");
        QTest::newRow("Alt+umlaut") << 0xe4 << Qt::KeyboardModifiers(Qt::AltModifier) << u"ä"_s
                                    << QByteArray("\x1b\xc3\xa4");
        QTest::newRow("Shift") << int(Qt::Key_Shift) << Qt::KeyboardModifiers(Qt::ShiftModifier) << QString()
                               << QByteArray();
    }

    void keys()
    {
        QFETCH(int, key);
        QFETCH(Qt::KeyboardModifiers, modifiers);
        QFETCH(QString, text);
        QFETCH(QByteArray, bytes);
        Screen screen(5, 20);
        QCOMPARE(screen.sendKey(key, modifiers, text), !bytes.isEmpty());
        QCOMPARE(screen.sent, bytes);
    }

    void modes()
    {
        Screen screen(5, 20);
        screen.show("\x1b[?1h");
        screen.sendKey(Qt::Key_Up, {}, {});
        QCOMPARE(screen.takeSent(), "\x1bOA");

        QVERIFY(!screen.bracketedPaste());
        screen.sendPaste(u"a\rb"_s);
        QCOMPARE(screen.takeSent(), "a\rb");
        screen.show("\x1b[?2004h");
        QVERIFY(screen.bracketedPaste());
        QCOMPARE(screen.sent, QByteArray());
        screen.sendPaste(u"a\rb"_s);
        QCOMPARE(screen.takeSent(), "\x1b[200~a\rb\x1b[201~");

        screen.sendMouseMove({3, 1}, {});
        screen.sendMouseButton(1, true, {});
        screen.sendMouseButton(1, false, {});
        QCOMPARE(screen.takeSent(), QByteArray());
        screen.show("\x1b[?1000h\x1b[?1006h");
        QCOMPARE(screen.mouseMode(), TerminalScreen::MouseMode::Click);
        screen.sendMouseButton(1, true, {});
        screen.sendMouseButton(1, false, {});
        QCOMPARE(screen.takeSent(), "\x1b[<0;4;2M\x1b[<0;4;2m");

        screen.show("\x1b[?1004h");
        screen.sendFocus(true);
        QCOMPARE(screen.takeSent(), "\x1b[I");
        screen.setReportedColors(0xff102030, 0xffffffff);
        screen.show("\x1b]10;?\x1b\\\x1b]11;?\x07");
        QCOMPARE(screen.takeSent(), "\x1b]10;rgb:1010/2020/3030\x1b\\\x1b]11;rgb:ffff/ffff/ffff\x1b\\");
    }

    void clipboardIsNotWritten()
    {
        QGuiApplication::clipboard()->setText(u"mine"_s);
        Screen screen(5, 20);
        screen.show("\x1b]52;c;ZXZpbA==\x07\x1b]52;c;?\x07ok");
        QCOMPARE(QGuiApplication::clipboard()->text(), "mine");
        QCOMPARE(screen.sent, QByteArray());
        QCOMPARE(screen.row(0), "ok");
    }

    // Answers arrive like something typed. None may contain a Return or another
    // key, or text that the program chose.
    void answersCannotType()
    {
        Screen screen(5, 20);
        screen.show("\x1b]2;\rid\r\x07");
        for (const QByteArray &question :
             {QByteArray("\x1b[c"), QByteArray("\x1b[>c"), QByteArray("\x1b[5n"), QByteArray("\x1b[6n"),
              QByteArray("\x1b[>q"), QByteArray("\x1b[21t"), QByteArray("\x1b[20t"), QByteArray("\x1b[?2004$p"),
              QByteArray("\x1bP$q\rid\r\x1b\\"), QByteArray("\x1bP$qm\x1b\\"), QByteArray("\x1bP+q\rid\r\x1b\\"),
              QByteArray("\x1b]10;\rid\r\x07"), QByteArray("\x1b]4;1;?\x07"), QByteArray("\x05")}) {
            screen.show(question);
            const QByteArray answer = screen.takeSent();
            for (const char byte : answer) {
                QVERIFY2(byte == '\x1b' || (byte >= ' ' && byte < '\x7f'), (question + answer).toPercentEncoding());
            }
            QVERIFY2(answer.isEmpty() || answer.startsWith('\x1b'), answer.toPercentEncoding());
            QVERIFY2(!answer.contains("id"), answer.toPercentEncoding());
        }
        // Keys do not pass through the same filter.
        screen.sendKey(Qt::Key_Return, {}, {});
        QCOMPARE(screen.sent, "\r");
    }

    // The time grows with the length and not with its square.
    void longLines()
    {
        Screen screen(5, 1000);
        screen.show("http://a/" + QByteArray(200000, ')'));
        QElapsedTimer elapsed;
        elapsed.start();
        const auto link = terminal::linkAt(screen, {0, 3});
        QVERIFY(link.has_value());
        QCOMPARE(link.value_or(terminal::Link{}).url.toString(), "http://a/");
        QVERIFY(!terminal::findNext(screen, u"nothing"_s, {0, 0}, false));
        QVERIFY2(elapsed.elapsed() < 2000, qPrintable(QString::number(elapsed.elapsed())));
    }

    void titleAndBell()
    {
        Screen screen(5, 20);
        const QSignalSpy titles(&screen, &TerminalScreen::titleChanged);
        const QSignalSpy bells(&screen, &TerminalScreen::bell);
        screen.show("\x1b]0;user@host: ~\x07\x07");
        QCOMPARE(screen.title(), "user@host: ~");
        QCOMPARE(titles.size(), 1);
        QCOMPARE(bells.size(), 1);
        // However often it rings, it is one signal for each part of the output.
        screen.show(QByteArray(1000, '\x07'));
        QCOMPARE(bells.size(), 2);
        screen.show(u"\x1b]2;a\u202eb\n  c\x1b\\"_s.toUtf8());
        QCOMPARE(screen.title(), "ab c");
        screen.show("\x1b]2;" + QByteArray(1000000, 'x') + "\x07");
        QCOMPARE(screen.title().size(), 200);
    }

    void pasteFilter()
    {
        QCOMPARE(terminal::cleanPaste(u"a\r\nb\nc\rd\te"_s), "a\rb\rc\rd\te");
        QCOMPARE(terminal::cleanPaste(u"x\x1b[201~y\x03\x7f\u009bz"_s), "x[201~yz");
        QCOMPARE(terminal::cleanPaste(u"日本 🙂 e\u0301"_s), u"日本 🙂 e\u0301"_s);
        QVERIFY(terminal::hasLineBreak(u"ls\n"_s));
        QVERIFY(terminal::hasLineBreak(u"a\u2028b"_s));
        QVERIFY(!terminal::hasLineBreak(u"ls -l"_s));
    }

    void paletteIsReadable()
    {
        struct Theme {
            bool dark;
            QRgb text;
            QRgb fill;
        };
        for (const Theme &theme : {Theme{false, 0xff12191c, 0xffffffff}, Theme{true, 0xffedf2f3, 0xff0f1416}}) {
            const terminal::ColorPalette palette(theme.dark);
            for (int index = 0; index < 256; ++index) {
                const CellColor color{CellColor::Kind::Indexed, std::uint8_t(index), 0, 0};
                const QRgb text = terminal::ColorPalette::readable(palette.text(color, theme.text), theme.fill, 4.5);
                QVERIFY2(terminal::ColorPalette::contrast(text, theme.fill) >= 4.5, qPrintable(QString::number(index)));
            }
            // The six colours that programs use for text are good as they are.
            for (int index = 1; index <= 6; ++index) {
                for (const int bright : {0, 8}) {
                    const CellColor color{CellColor::Kind::Indexed, std::uint8_t(index + bright), 0, 0};
                    const double contrast = terminal::ColorPalette::contrast(palette.text(color, 0), theme.fill);
                    QVERIFY2(contrast >= 4.5, qPrintable(u"%1: %2"_s.arg(index + bright).arg(contrast)));
                }
            }
        }
        QCOMPARE(terminal::ColorPalette().text({CellColor::Kind::Indexed, 196, 0, 0}, 0), 0xffff0000);
        QCOMPARE(terminal::ColorPalette().text({CellColor::Kind::Indexed, 255, 0, 0}, 0), 0xffeeeeee);
    }

    void startPlan()
    {
        const QString home = QDir::homePath();
        QCOMPARE(StartPlan::make({}, u"/usr"_s).directory, home);
        QCOMPARE(StartPlan::make({u"share"_s}, u"/usr"_s).directory, "/usr/share");
        QVERIFY(StartPlan::make({u"share"_s}, u"/usr"_s).command.isEmpty());
        QCOMPARE(StartPlan::make({u"file:///usr/share"_s}, u"/"_s).directory, "/usr/share");
        QCOMPARE(StartPlan::make({u"top"_s}, u"/usr"_s).command, QStringList{u"top"_s});
        QCOMPARE(StartPlan::make({u"top"_s}, u"/usr"_s).directory, "/usr");
        QCOMPARE(StartPlan::make({u"ls"_s, u"/usr"_s}, u"/"_s).command, (QStringList{u"ls"_s, u"/usr"_s}));
        QCOMPARE(StartPlan::make({u"sh -c \"a b\""_s}, u"/"_s).command, (QStringList{u"sh"_s, u"-c"_s, u"a b"_s}));
    }

    void settings()
    {
        {
            TerminalSettings settings;
            QCOMPARE(settings.fontSize(), 14);
            settings.setFontSize(500);
            QCOMPARE(settings.fontSize(), TerminalSettings::MaximumFontSize);
            settings.setCursorShape(TerminalSettings::Bar);
            settings.setScrollbackLines(5000);
            const QString family = settings.fontFamily();
            settings.setFontFamily(u"Inter"_s);
            QCOMPARE(settings.fontFamily(), family);
            QVERIFY(settings.monospaceFamilies().contains(family));
        }
        {
            const TerminalSettings settings;
            QCOMPARE(settings.fontSize(), TerminalSettings::MaximumFontSize);
            QCOMPARE(settings.cursorShape(), TerminalSettings::Bar);
            QCOMPARE(settings.scrollbackLines(), 5000);
        }
        QSettings(u"nexus-os"_s, u"NexusTerminal"_s).setValue("fontSize", u"huge"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Ignoring .*fontSize"));
        QCOMPARE(TerminalSettings().fontSize(), 14);
    }

    // Whatever a program writes, and however the window changes meanwhile, the
    // terminal must survive it.
    void garbage()
    {
        QRandomGenerator random(1);
        const QByteArrayList pieces{"\x1b[",       "\x1b]",
                                    "\x1bP",       "\x1b[?1049h",
                                    "\x1b[?1049l", "\x1b[2J",
                                    "\r\n",        "\x07",
                                    "\x1b[99999",  ";",
                                    "H",           "L",
                                    "M",           "S",
                                    "T",           "@",
                                    "P",           "m",
                                    "r",           "\xe6\x97\xa5",
                                    "e\xcc\x81",   "\xf0\x9f\x99\x82",
                                    "\x1b#3",      "\x1b[3J",
                                    "\x1b\x63",    "text text ",
                                    "\x1b[?7l",    "\x1b[?69h",
                                    "\t"};
        for (int run = 0; run < 20; ++run) {
            Screen screen(24, 80);
            screen.setScrollbackLimit(100);
            for (int i = 0; i < 3000; ++i) {
                QByteArray bytes = pieces.at(random.bounded(pieces.size()));
                if (random.bounded(4) == 0) {
                    bytes += char(random.bounded(256));
                }
                screen.show(bytes.repeated(random.bounded(1, 5)));
                if (random.bounded(50) == 0) {
                    screen.resize(random.bounded(1, 60), random.bounded(5, 200));
                }
            }
            QVERIFY(screen.screenTop() - screen.firstLine() <= 100);
            QVERIFY(!terminal::textOf(screen, {{0, 0}, {screen.endLine(), 0}}).isNull());
        }
    }
};

QTEST_MAIN(TestTerminalScreen)
#include "tst_terminalscreen.moc"
