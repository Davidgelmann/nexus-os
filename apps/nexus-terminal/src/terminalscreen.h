#pragma once

#include "colorpalette.h"

#include <QByteArray>
#include <QObject>
#include <QPoint>
#include <QString>

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

struct VTerm;
struct VTermScreen;
struct VTermState;

namespace terminal
{

enum CellFlag : std::uint16_t {
    Bold = 1 << 0,
    Italic = 1 << 1,
    Strike = 1 << 2,
    Reverse = 1 << 3,
    Conceal = 1 << 4,
    UnderlineSingle = 1 << 5,
    UnderlineDouble = 1 << 6,
    UnderlineCurly = 1 << 7,
    /// The character covers this cell and the next one.
    Wide = 1 << 8,
    /// Second half of a wide character.
    WideTail = 1 << 9,
};

/// Kept small, because the scrollback holds millions of them.
struct Cell {
    /// 0 for a cell that nothing was written to.
    char32_t character = 0;
    CellColor text;
    CellColor fill;
    std::uint16_t flags = 0;
    /// 0, or 1 + index of the combining marks in Line::marks.
    std::uint16_t marks = 0;

    bool operator==(const Cell &) const = default;
};

struct Line {
    /// Empty cells at the end are left out.
    std::vector<Cell> cells;
    std::vector<std::u32string> marks;
    /// The text goes on in the next line, because the window was too narrow.
    bool wrapped = false;

    /// The character with its marks, or a space for an empty cell.
    [[nodiscard]] QString cellText(int column) const;
    /// Bytes that this line takes.
    [[nodiscard]] std::size_t memory() const;
};

} // namespace terminal

/// State of the terminal: what libvterm makes of the bytes a program writes,
/// plus the lines that scrolled off the top. It knows nothing about processes
/// and windows.
///
/// Lines are addressed by a number that stays the same while they scroll:
/// firstLine() is the oldest line, screenTop() the first one on the screen.
class TerminalScreen : public QObject
{
    Q_OBJECT

public:
    enum class CursorShape {
        Default,
        Block,
        Underline,
        Bar,
    };
    enum class MouseMode {
        None,
        Click,
        Drag,
        Move,
    };

    static constexpr int MinimumColumns = 10;
    static constexpr int MaximumColumns = 1000;
    static constexpr int MinimumRows = 2;
    static constexpr int MaximumRows = 500;
    /// Limit of the scrollback besides the number of lines, because a program
    /// can write lines that are very long or full of combining marks.
    static constexpr std::size_t MaximumScrollbackBytes = std::size_t{256} * 1024 * 1024;

    TerminalScreen(int rows, int columns, QObject *parent = nullptr);
    ~TerminalScreen() override;
    Q_DISABLE_COPY_MOVE(TerminalScreen)

    /// Interprets output of the program. Call flush() after the last part.
    void feed(QByteArrayView bytes);
    void flush();
    /// Undoes what a program that crashed left switched on, such as the mouse
    /// or the alternate screen, and starts a new line for the next one.
    void resetModes();
    void resize(int rows, int columns);

    [[nodiscard]] int rows() const { return m_rows; }
    [[nodiscard]] int columns() const { return m_columns; }
    [[nodiscard]] qint64 firstLine() const { return m_dropped; }
    [[nodiscard]] qint64 screenTop() const { return m_dropped + qint64(m_scrollback.size()); }
    [[nodiscard]] qint64 endLine() const { return screenTop() + m_rows; }
    /// An empty line for numbers out of range.
    [[nodiscard]] const terminal::Line &line(qint64 number) const;
    void setScrollbackLimit(int lines, std::size_t bytes = MaximumScrollbackBytes);
    [[nodiscard]] std::size_t scrollbackBytes() const { return m_scrollbackBytes; }

    /// Column and row on the screen.
    [[nodiscard]] QPoint cursor() const { return m_cursor; }
    [[nodiscard]] bool cursorVisible() const { return m_cursorVisible; }
    [[nodiscard]] bool cursorBlinks() const { return m_cursorBlinks; }
    /// Default when the program did not choose one.
    [[nodiscard]] CursorShape cursorShape() const;
    [[nodiscard]] bool alternateScreen() const { return m_alternateScreen; }
    [[nodiscard]] MouseMode mouseMode() const { return m_mouseMode; }
    [[nodiscard]] bool bracketedPaste();
    [[nodiscard]] QString title() const { return m_title; }

    /// Colours reported to programs that ask, which use them to find out
    /// whether the theme is dark.
    void setReportedColors(QRgb text, QRgb fill);
    /// True while output() sends an answer to the program, not the user's input.
    [[nodiscard]] bool isAnswering() const { return m_feeding; }

    // What the user does. The results are sent with output().
    /// Returns false for keys that mean nothing to a terminal.
    bool sendKey(int key, Qt::KeyboardModifiers modifiers, const QString &text);
    void sendText(const QString &text);
    /// `text` must have passed terminal::cleanPaste().
    void sendPaste(const QString &text);
    void sendMouseMove(QPoint cell, Qt::KeyboardModifiers modifiers);
    /// Button 1 is left, 2 middle, 3 right, 4 and 5 the wheel.
    void sendMouseButton(int button, bool pressed, Qt::KeyboardModifiers modifiers);
    void sendFocus(bool focused);

Q_SIGNALS:
    /// Bytes for the program.
    void output(const QByteArray &bytes);
    /// The rows from `first` to `last` of the screen, the scrollback or the
    /// cursor changed. `first` is greater than `last` if no row did.
    void updated(int first, int last);
    void titleChanged();
    void bell();

private:
    struct Callbacks;

    void trimScrollback();
    void refreshRow(int row);
    void damage(int first, int last);
    void write(const QByteArray &bytes);
    [[nodiscard]] bool typeCharacter(char32_t character, Qt::KeyboardModifiers modifiers);

    struct Deleter {
        void operator()(VTerm *terminal) const;
    };
    std::unique_ptr<VTerm, Deleter> m_terminal;
    VTermScreen *m_screen = nullptr;
    VTermState *m_state = nullptr;

    int m_rows;
    int m_columns;
    std::vector<terminal::Line> m_lines;
    std::deque<terminal::Line> m_scrollback;
    qint64 m_dropped = 0;
    std::size_t m_scrollbackLimit = 10000;
    std::size_t m_scrollbackBytes = 0;
    std::size_t m_scrollbackByteLimit = MaximumScrollbackBytes;
    int m_dirtyFirst = 0;
    int m_dirtyLast = -1;
    bool m_changed = false;
    // Counts the lines that a resize moves to the scrollback, or -1.
    int m_resizePushes = -1;

    QPoint m_cursor;
    bool m_cursorVisible = true;
    bool m_cursorBlinks = true;
    int m_cursorShape = 1;
    bool m_cursorChosen = false;
    bool m_alternateScreen = false;
    MouseMode m_mouseMode = MouseMode::None;
    QString m_title;
    QByteArray m_titleBytes;
    QByteArray m_colorQuery;
    QRgb m_reportedText = 0xff000000;
    QRgb m_reportedFill = 0xffffffff;
    bool m_feeding = false;
    bool m_titleDirty = false;
    bool m_rang = false;
    // Catches output instead of sending it, to ask libvterm for its modes.
    QByteArray *m_probe = nullptr;
};
