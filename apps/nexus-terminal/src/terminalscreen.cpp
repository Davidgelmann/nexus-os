#include "terminalscreen.h"

#include "pastefilter.h"

#include <vterm.h>

#include <algorithm>
#include <span>
#include <utility>

using namespace Qt::StringLiterals;
using terminal::Cell;
using terminal::CellColor;
using terminal::Line;

namespace
{

// Longer titles and queries from a program are cut off.
constexpr qsizetype MaximumString = 4096;
constexpr auto WideTailCharacter = char32_t(-1);

CellColor fromVterm(const VTermColor &color)
{
    if (VTERM_COLOR_IS_DEFAULT_FG(&color) || VTERM_COLOR_IS_DEFAULT_BG(&color)) {
        return {};
    }
    if (VTERM_COLOR_IS_INDEXED(&color)) {
        return {CellColor::Kind::Indexed, color.indexed.idx, 0, 0};
    }
    return {CellColor::Kind::Rgb, color.rgb.red, color.rgb.green, color.rgb.blue};
}

VTermColor toVterm(CellColor color, const VTermColor &fallback)
{
    VTermColor result = fallback;
    if (color.kind == CellColor::Kind::Indexed) {
        vterm_color_indexed(&result, color.red);
    } else if (color.kind == CellColor::Kind::Rgb) {
        vterm_color_rgb(&result, color.red, color.green, color.blue);
    }
    return result;
}

Cell fromVterm(const VTermScreenCell &source, Line &line)
{
    Cell cell;
    cell.text = fromVterm(source.fg);
    cell.fill = fromVterm(source.bg);
    unsigned flags = 0;
    const auto add = [&flags](bool set, terminal::CellFlag flag) { flags |= set ? unsigned(flag) : 0U; };
    add(source.attrs.bold, terminal::Bold);
    add(source.attrs.italic, terminal::Italic);
    add(source.attrs.strike, terminal::Strike);
    add(source.attrs.reverse, terminal::Reverse);
    add(source.attrs.conceal, terminal::Conceal);
    add(source.attrs.underline == VTERM_UNDERLINE_SINGLE, terminal::UnderlineSingle);
    add(source.attrs.underline == VTERM_UNDERLINE_DOUBLE, terminal::UnderlineDouble);
    add(source.attrs.underline == VTERM_UNDERLINE_CURLY, terminal::UnderlineCurly);
    if (source.chars[0] == WideTailCharacter) {
        cell.flags = std::uint16_t(flags | terminal::WideTail);
        return cell;
    }
    add(source.width > 1, terminal::Wide);
    cell.flags = std::uint16_t(flags);
    cell.character = source.chars[0];
    if (source.chars[0] != 0 && source.chars[1] != 0) {
        std::u32string marks;
        for (const uint32_t mark : std::span(source.chars).subspan(1)) {
            if (mark == 0) {
                break;
            }
            marks += char32_t(mark);
        }
        line.marks.push_back(std::move(marks));
        cell.marks = std::uint16_t(line.marks.size());
    }
    return cell;
}

void trim(Line &line)
{
    while (!line.cells.empty() && line.cells.back() == Cell{}) {
        line.cells.pop_back();
    }
}

VTermModifier toVterm(Qt::KeyboardModifiers modifiers)
{
    unsigned result = VTERM_MOD_NONE;
    result |= modifiers.testFlag(Qt::ShiftModifier) ? unsigned(VTERM_MOD_SHIFT) : 0U;
    result |= modifiers.testFlag(Qt::AltModifier) ? unsigned(VTERM_MOD_ALT) : 0U;
    result |= modifiers.testFlag(Qt::ControlModifier) ? unsigned(VTERM_MOD_CTRL) : 0U;
    return VTermModifier(result);
}

VTermKey toVterm(int key)
{
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return VTERM_KEY_ENTER;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return VTERM_KEY_TAB;
    case Qt::Key_Backspace:
        return VTERM_KEY_BACKSPACE;
    case Qt::Key_Escape:
        return VTERM_KEY_ESCAPE;
    case Qt::Key_Up:
        return VTERM_KEY_UP;
    case Qt::Key_Down:
        return VTERM_KEY_DOWN;
    case Qt::Key_Left:
        return VTERM_KEY_LEFT;
    case Qt::Key_Right:
        return VTERM_KEY_RIGHT;
    case Qt::Key_Insert:
        return VTERM_KEY_INS;
    case Qt::Key_Delete:
        return VTERM_KEY_DEL;
    case Qt::Key_Home:
        return VTERM_KEY_HOME;
    case Qt::Key_End:
        return VTERM_KEY_END;
    case Qt::Key_PageUp:
        return VTERM_KEY_PAGEUP;
    case Qt::Key_PageDown:
        return VTERM_KEY_PAGEDOWN;
    default:
        break;
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12) {
        return VTermKey(VTERM_KEY_FUNCTION(key - Qt::Key_F1 + 1));
    }
    return VTERM_KEY_NONE;
}

// The control character that a key makes together with Ctrl, or -1. Digits and
// some signs have one for historical reasons.
int controlCharacter(char32_t character)
{
    if (character >= U'a' && character <= U'z') {
        return int(character - U'a' + 1);
    }
    if (character >= U'@' && character <= U'_') {
        return int(character - U'@');
    }
    if (character >= U'3' && character <= U'7') {
        return int(character - U'3' + 0x1b);
    }
    switch (character) {
    case U' ':
    case U'2':
        return 0;
    case U'/':
    case U'-':
        return 0x1f;
    case U'8':
    case U'?':
        return 0x7f;
    default:
        return -1;
    }
}

QByteArray colorReport(int command, QRgb color)
{
    const auto channel = [](int value) { return u"%1"_s.arg(value * 0x101, 4, 16, '0'_L1); };
    return u"\x1b]%1;rgb:%2/%3/%4\x1b\\"_s
        .arg(QString::number(command), channel(qRed(color)), channel(qGreen(color)), channel(qBlue(color)))
        .toLatin1();
}

} // namespace

QString terminal::Line::cellText(int column) const
{
    if (column < 0 || std::size_t(column) >= cells.size()) {
        return u" "_s;
    }
    const Cell &cell = cells[std::size_t(column)];
    if ((cell.flags & WideTail) != 0) {
        return {};
    }
    if (cell.character == 0) {
        return u" "_s;
    }
    QString result = QString::fromUcs4(&cell.character, 1);
    if (cell.marks != 0) {
        result += QString::fromStdU32String(marks[cell.marks - 1U]);
    }
    return result;
}

std::size_t terminal::Line::memory() const
{
    std::size_t bytes = sizeof(Line) + (cells.capacity() * sizeof(Cell)) + (marks.capacity() * sizeof(std::u32string));
    for (const std::u32string &mark : marks) {
        // Short strings are stored in the object itself.
        if (mark.capacity() > std::u32string().capacity()) {
            bytes += (mark.capacity() + 1) * sizeof(char32_t);
        }
    }
    return bytes;
}

/// The functions that libvterm calls. `user` is the TerminalScreen.
struct TerminalScreen::Callbacks {
    static TerminalScreen &self(void *user) { return *static_cast<TerminalScreen *>(user); }

    static int damage(VTermRect rect, void *user)
    {
        // The row above, because its `wrapped` depends on this one.
        self(user).damage(rect.start_row - 1, rect.end_row - 1);
        return 1;
    }

    static int moveCursor(VTermPos position, VTermPos /*old*/, int /*visible*/, void *user)
    {
        self(user).m_cursor = {position.col, position.row};
        self(user).m_changed = true;
        return 1;
    }

    static int setProperty(VTermProp property, VTermValue *value, void *user)
    {
        TerminalScreen &screen = self(user);
        screen.m_changed = true;
        switch (property) {
        case VTERM_PROP_CURSORVISIBLE:
            screen.m_cursorVisible = value->boolean != 0;
            break;
        case VTERM_PROP_CURSORBLINK:
            screen.m_cursorBlinks = value->boolean != 0;
            break;
        case VTERM_PROP_CURSORSHAPE:
            screen.m_cursorShape = value->number;
            // Programs return to a blinking block when they want the default.
            // libvterm reports the blinking first. Without a shape it is only
            // a mode that programs such as less change when they end.
            screen.m_cursorChosen = value->number != VTERM_PROP_CURSORSHAPE_BLOCK || !screen.m_cursorBlinks;
            break;
        case VTERM_PROP_ALTSCREEN:
            screen.m_alternateScreen = value->boolean != 0;
            break;
        case VTERM_PROP_MOUSE:
            screen.m_mouseMode = MouseMode(value->number);
            break;
        case VTERM_PROP_TITLE:
            if (append(screen.m_titleBytes, value->string)) {
                const QString title = terminal::cleanTitle(QString::fromUtf8(screen.m_titleBytes));
                if (title != screen.m_title) {
                    screen.m_title = title;
                    screen.m_titleDirty = true;
                }
            }
            break;
        default:
            break;
        }
        return 1;
    }

    static int bell(void *user)
    {
        self(user).m_rang = true;
        return 1;
    }

    static int pushLine(int columns, const VTermScreenCell *cells, void *user)
    {
        TerminalScreen &screen = self(user);
        Line line;
        line.cells.reserve(std::size_t(columns));
        for (const VTermScreenCell &cell : std::span(cells, std::size_t(columns))) {
            line.cells.push_back(fromVterm(cell, line));
        }
        if (screen.m_resizePushes >= 0) {
            // m_lines still has the rows from before the resize.
            const auto row = std::size_t(screen.m_resizePushes++);
            line.wrapped = row < screen.m_lines.size() && screen.m_lines[row].wrapped;
        } else {
            // libvterm already moved the information about the rows up by one,
            // so row 0 is the line after this one. A wide character that did
            // not fit can leave the last cell empty.
            const bool full = line.cells.size() < 2 || line.cells.back().character != 0 ||
                              line.cells.back().flags != 0 || line.cells[line.cells.size() - 2].character != 0;
            line.wrapped = full && vterm_state_get_lineinfo(screen.m_state, 0)->continuation != 0;
        }
        trim(line);
        line.cells.shrink_to_fit();
        line.marks.shrink_to_fit();
        screen.m_scrollbackBytes += line.memory();
        screen.m_scrollback.push_back(std::move(line));
        screen.trimScrollback();
        screen.m_changed = true;
        return 1;
    }

    static int popLine(int columns, VTermScreenCell *cells, void *user)
    {
        TerminalScreen &screen = self(user);
        if (screen.m_scrollback.empty()) {
            return 0;
        }
        screen.m_scrollbackBytes -= screen.m_scrollback.back().memory();
        const Line line = std::move(screen.m_scrollback.back());
        screen.m_scrollback.pop_back();
        VTermColor text;
        VTermColor fill;
        vterm_state_get_default_colors(screen.m_state, &text, &fill);
        const std::span target(cells, std::size_t(columns));
        for (std::size_t column = 0; column < target.size(); ++column) {
            Cell cell = column < line.cells.size() ? line.cells[column] : Cell{};
            if ((cell.flags & terminal::Wide) != 0 && column + 1 == target.size()) {
                cell = {};
            }
            VTermScreenCell result{};
            const auto has = [&cell](terminal::CellFlag flag) { return (cell.flags & flag) != 0 ? 1U : 0U; };
            result.width = has(terminal::Wide) != 0 ? 2 : 1;
            result.chars[0] = has(terminal::WideTail) != 0 ? uint32_t(WideTailCharacter) : uint32_t(cell.character);
            if (cell.marks != 0) {
                const std::u32string &marks = line.marks[cell.marks - 1U];
                std::ranges::copy(marks.substr(0, VTERM_MAX_CHARS_PER_CELL - 1), std::begin(result.chars) + 1);
            }
            result.attrs.bold = has(terminal::Bold) & 1U;
            result.attrs.italic = has(terminal::Italic) & 1U;
            result.attrs.strike = has(terminal::Strike) & 1U;
            result.attrs.reverse = has(terminal::Reverse) & 1U;
            result.attrs.conceal = has(terminal::Conceal) & 1U;
            result.attrs.underline = (has(terminal::UnderlineSingle) != 0   ? unsigned(VTERM_UNDERLINE_SINGLE)
                                      : has(terminal::UnderlineDouble) != 0 ? unsigned(VTERM_UNDERLINE_DOUBLE)
                                      : has(terminal::UnderlineCurly) != 0  ? unsigned(VTERM_UNDERLINE_CURLY)
                                                                            : unsigned(VTERM_UNDERLINE_OFF)) &
                                     3U;
            result.fg = toVterm(cell.text, text);
            result.bg = toVterm(cell.fill, fill);
            target[column] = result;
        }
        screen.m_changed = true;
        return 1;
    }

    static int clearScrollback(void *user)
    {
        TerminalScreen &screen = self(user);
        screen.m_dropped = screen.screenTop();
        screen.m_scrollback.clear();
        screen.m_scrollbackBytes = 0;
        screen.m_changed = true;
        return 1;
    }

    // Answers the questions for the text and background colour, which libvterm
    // does not know. Everything else, such as access to the clipboard with
    // OSC 52, is ignored on purpose.
    static int unknownOsc(int command, VTermStringFragment fragment, void *user)
    {
        TerminalScreen &screen = self(user);
        if (command != 10 && command != 11) {
            return 0;
        }
        if (append(screen.m_colorQuery, fragment) && screen.m_colorQuery == "?") {
            screen.write(colorReport(command, command == 10 ? screen.m_reportedText : screen.m_reportedFill));
        }
        return 1;
    }

    static void output(const char *bytes, std::size_t length, void *user)
    {
        self(user).write(QByteArray(bytes, qsizetype(length)));
    }

    // Collects a string that arrives in parts. True after the last one.
    static bool append(QByteArray &target, const VTermStringFragment &fragment)
    {
        if (fragment.initial) {
            target.clear();
        }
        const qsizetype space = MaximumString - target.size();
        target.append(fragment.str, std::min(space, qsizetype(fragment.len)));
        return fragment.final;
    }
};

void TerminalScreen::Deleter::operator()(VTerm *terminal) const
{
    vterm_free(terminal);
}

TerminalScreen::TerminalScreen(int rows, int columns, QObject *parent)
    : QObject(parent)
    , m_rows(std::clamp(rows, MinimumRows, MaximumRows))
    , m_columns(std::clamp(columns, MinimumColumns, MaximumColumns))
{
    static constexpr VTermScreenCallbacks ScreenCallbacks{
        .damage = &Callbacks::damage,
        .moverect = nullptr,
        .movecursor = &Callbacks::moveCursor,
        .settermprop = &Callbacks::setProperty,
        .bell = &Callbacks::bell,
        .resize = nullptr,
        .sb_pushline = &Callbacks::pushLine,
        .sb_popline = &Callbacks::popLine,
        .sb_clear = &Callbacks::clearScrollback,
    };
    static constexpr VTermStateFallbacks Fallbacks{
        .control = nullptr,
        .csi = nullptr,
        .osc = &Callbacks::unknownOsc,
        .dcs = nullptr,
        .apc = nullptr,
        .pm = nullptr,
        .sos = nullptr,
    };

    m_terminal.reset(vterm_new(m_rows, m_columns));
    vterm_set_utf8(m_terminal.get(), 1);
    vterm_output_set_callback(m_terminal.get(), &Callbacks::output, this);
    m_state = vterm_obtain_state(m_terminal.get());
    m_screen = vterm_obtain_screen(m_terminal.get());
    vterm_screen_set_callbacks(m_screen, &ScreenCallbacks, this);
    vterm_screen_set_unrecognised_fallbacks(m_screen, &Fallbacks, this);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCREEN);
    vterm_screen_reset(m_screen, 1);
    m_lines.resize(std::size_t(m_rows));
    damage(0, m_rows - 1);
    flush();
}

TerminalScreen::~TerminalScreen() = default;

void TerminalScreen::feed(QByteArrayView bytes)
{
    m_feeding = true;
    vterm_input_write(m_terminal.get(), bytes.data(), std::size_t(bytes.size()));
    m_feeding = false;
}

void TerminalScreen::flush()
{
    // Once for all output since the last time, however often it happened.
    if (std::exchange(m_rang, false)) {
        Q_EMIT bell();
    }
    if (std::exchange(m_titleDirty, false)) {
        Q_EMIT titleChanged();
    }
    vterm_screen_flush_damage(m_screen);
    if (m_dirtyFirst > m_dirtyLast && !m_changed) {
        return;
    }
    const int first = m_dirtyFirst;
    const int last = m_dirtyLast;
    for (int row = first; row <= last; ++row) {
        refreshRow(row);
    }
    m_dirtyFirst = m_rows;
    m_dirtyLast = -1;
    m_changed = false;
    Q_EMIT updated(first, last);
}

void TerminalScreen::resetModes()
{
    // Ends a sequence that is not complete.
    feed("\x18");
    if (m_alternateScreen) {
        feed("\x1b[?1049l");
    }
    // The soft reset keeps the text, but not the place of the cursor.
    const QPoint place = m_cursor;
    feed("\x1b[!p\x1b[?1000l\x1b[?1006l\x1b]2;\x07");
    feed("\x1b[" + QByteArray::number(place.y() + 1) + ";1H");
    if (place.x() > 0) {
        feed("\r\n");
    }
    flush();
}

void TerminalScreen::damage(int first, int last)
{
    m_dirtyFirst = std::clamp(first, 0, m_dirtyFirst > m_dirtyLast ? m_rows - 1 : m_dirtyFirst);
    m_dirtyLast = std::clamp(last, m_dirtyLast, m_rows - 1);
}

void TerminalScreen::refreshRow(int row)
{
    Line &line = m_lines[std::size_t(row)];
    line.cells.clear();
    line.marks.clear();
    for (int column = 0; column < m_columns; ++column) {
        VTermScreenCell cell;
        vterm_screen_get_cell(m_screen, {.row = row, .col = column}, &cell);
        line.cells.push_back(fromVterm(cell, line));
    }
    trim(line);
    line.wrapped = row + 1 < m_rows && vterm_state_get_lineinfo(m_state, row + 1)->continuation != 0;
}

void TerminalScreen::resize(int rows, int columns)
{
    rows = std::clamp(rows, MinimumRows, MaximumRows);
    columns = std::clamp(columns, MinimumColumns, MaximumColumns);
    if (rows == m_rows && columns == m_columns) {
        return;
    }
    flush();
    m_resizePushes = 0;
    vterm_set_size(m_terminal.get(), rows, columns);
    vterm_screen_flush_damage(m_screen);
    m_resizePushes = -1;
    m_rows = rows;
    m_columns = columns;
    m_lines.assign(std::size_t(rows), {});
    VTermPos cursor;
    vterm_state_get_cursorpos(m_state, &cursor);
    m_cursor = {cursor.col, cursor.row};
    m_dirtyFirst = 0;
    m_dirtyLast = rows - 1;
    flush();
}

const Line &TerminalScreen::line(qint64 number) const
{
    static const Line Empty;
    if (number < firstLine() || number >= endLine()) {
        return Empty;
    }
    const qint64 top = screenTop();
    return number < top ? m_scrollback[std::size_t(number - m_dropped)] : m_lines[std::size_t(number - top)];
}

void TerminalScreen::setScrollbackLimit(int lines, std::size_t bytes)
{
    m_scrollbackLimit = std::size_t(std::max(lines, 0));
    m_scrollbackByteLimit = bytes;
    trimScrollback();
    flush();
}

void TerminalScreen::trimScrollback()
{
    while (m_scrollback.size() > m_scrollbackLimit ||
           (m_scrollbackBytes > m_scrollbackByteLimit && !m_scrollback.empty())) {
        m_scrollbackBytes -= m_scrollback.front().memory();
        m_scrollback.pop_front();
        ++m_dropped;
        m_changed = true;
    }
}

TerminalScreen::CursorShape TerminalScreen::cursorShape() const
{
    switch (m_cursorShape) {
    case VTERM_PROP_CURSORSHAPE_UNDERLINE:
        return CursorShape::Underline;
    case VTERM_PROP_CURSORSHAPE_BAR_LEFT:
        return CursorShape::Bar;
    default:
        return m_cursorChosen ? CursorShape::Block : CursorShape::Default;
    }
}

bool TerminalScreen::bracketedPaste()
{
    // libvterm has no question for this mode, but marks a paste only in it.
    QByteArray caught;
    m_probe = &caught;
    vterm_keyboard_start_paste(m_terminal.get());
    m_probe = nullptr;
    return !caught.isEmpty();
}

void TerminalScreen::setReportedColors(QRgb text, QRgb fill)
{
    m_reportedText = text;
    m_reportedFill = fill;
}

void TerminalScreen::write(const QByteArray &bytes)
{
    if (m_probe != nullptr) {
        *m_probe += bytes;
    } else if (m_feeding) {
        // An answer to a question from the program. It arrives like something
        // typed, so it must never be able to press Return in a shell.
        QByteArray answer = bytes;
        answer.removeIf([](char byte) { return (byte >= 0 && byte < ' ' && byte != '\x1b') || byte == '\x7f'; });
        Q_EMIT output(answer);
    } else {
        Q_EMIT output(bytes);
    }
}

bool TerminalScreen::typeCharacter(char32_t character, Qt::KeyboardModifiers modifiers)
{
    // libvterm sends CSI u sequences for keys such as Ctrl+J, which shells do
    // not know. These are the bytes that terminals have always sent.
    QByteArray bytes;
    if (modifiers.testFlag(Qt::ControlModifier)) {
        const int control = controlCharacter(character);
        if (control < 0) {
            return false;
        }
        bytes = QByteArray(1, char(control));
    } else {
        bytes = QString::fromUcs4(&character, 1).toUtf8();
    }
    if (modifiers.testFlag(Qt::AltModifier)) {
        bytes.prepend('\x1b');
    }
    write(bytes);
    return true;
}

bool TerminalScreen::sendKey(int key, Qt::KeyboardModifiers modifiers, const QString &text)
{
    const VTermKey special = toVterm(key);
    if (special != VTERM_KEY_NONE) {
        if (key == Qt::Key_Backtab) {
            modifiers |= Qt::ShiftModifier;
        }
        if (special == VTERM_KEY_BACKSPACE && modifiers.testFlag(Qt::ControlModifier)) {
            return typeCharacter(U'h', modifiers);
        }
        // Combinations of these keys have no traditional code either.
        if (special == VTERM_KEY_ENTER || special == VTERM_KEY_BACKSPACE || special == VTERM_KEY_ESCAPE) {
            modifiers &= ~(Qt::ShiftModifier | Qt::ControlModifier);
        } else if (special == VTERM_KEY_TAB) {
            modifiers &= ~Qt::ControlModifier;
        }
        vterm_keyboard_key(m_terminal.get(), special, toVterm(modifiers));
        return true;
    }
    if (modifiers.testFlag(Qt::MetaModifier)) {
        return false;
    }
    if (modifiers.testFlag(Qt::ControlModifier)) {
        // With a layout that has no Latin letters only the text is right.
        if (text.size() == 1 && text.at(0) < u' ') {
            return typeCharacter(char32_t(text.at(0).unicode() + U'@'), modifiers);
        }
        return key > 0 && key < Qt::Key_Escape && typeCharacter(QChar::toLower(char32_t(key)), modifiers);
    }
    if (text.isEmpty() || (text.at(0).category() == QChar::Other_Control && text.at(0) != u'\x7f')) {
        return false;
    }
    const QList<uint> characters = text.toUcs4();
    if (modifiers.testFlag(Qt::AltModifier)) {
        return std::ranges::all_of(characters,
                                   [&](uint character) { return typeCharacter(char32_t(character), modifiers); });
    }
    sendText(text);
    return true;
}

void TerminalScreen::sendText(const QString &text)
{
    const QList<uint> characters = text.toUcs4();
    for (const uint character : characters) {
        vterm_keyboard_unichar(m_terminal.get(), character, VTERM_MOD_NONE);
    }
}

void TerminalScreen::sendPaste(const QString &text)
{
    vterm_keyboard_start_paste(m_terminal.get());
    write(text.toUtf8());
    vterm_keyboard_end_paste(m_terminal.get());
}

void TerminalScreen::sendMouseMove(QPoint cell, Qt::KeyboardModifiers modifiers)
{
    vterm_mouse_move(m_terminal.get(), std::clamp(cell.y(), 0, m_rows - 1), std::clamp(cell.x(), 0, m_columns - 1),
                     toVterm(modifiers));
}

void TerminalScreen::sendMouseButton(int button, bool pressed, Qt::KeyboardModifiers modifiers)
{
    vterm_mouse_button(m_terminal.get(), button, pressed, toVterm(modifiers));
}

void TerminalScreen::sendFocus(bool focused)
{
    if (focused) {
        vterm_state_focus_in(m_state);
    } else {
        vterm_state_focus_out(m_state);
    }
}
