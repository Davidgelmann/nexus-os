#include "terminalview.h"

#include "pastefilter.h"

#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QInputMethod>
#include <QQuickWindow>
#include <QStyleHints>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;
using terminal::Position;
using terminal::Range;
using Highlight = TerminalPainter::Highlight;

namespace
{

constexpr int WheelStep = 120;
constexpr int LinesPerStep = 3;
// The cursor stops blinking when nothing happens, so an idle terminal does not
// wake the computer.
constexpr int BlinksWhenIdle = 20;

// Keys that belong to the window. All others go to the program, also those that
// other applications use, such as Ctrl+Q.
bool isWindowShortcut(const QKeyEvent &event)
{
    const auto modifiers = event.modifiers() & ~Qt::KeypadModifier;
    const int key = event.key();
    if (modifiers == (Qt::ControlModifier | Qt::ShiftModifier)) {
        for (const int letter :
             {Qt::Key_C, Qt::Key_V, Qt::Key_T, Qt::Key_W, Qt::Key_F, Qt::Key_A, Qt::Key_Plus, Qt::Key_Equal}) {
            if (key == letter) {
                return true;
            }
        }
        return false;
    }
    if (modifiers == Qt::ControlModifier) {
        for (const int other :
             {Qt::Key_PageUp, Qt::Key_PageDown, Qt::Key_Plus, Qt::Key_Equal, Qt::Key_Minus, Qt::Key_0, Qt::Key_Comma}) {
            if (key == other) {
                return true;
            }
        }
    }
    return false;
}

int reportedButton(Qt::MouseButton button)
{
    switch (button) {
    case Qt::LeftButton:
        return 1;
    case Qt::MiddleButton:
        return 2;
    case Qt::RightButton:
        return 3;
    default:
        return 0;
    }
}

} // namespace

TerminalView::TerminalView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setCursor(Qt::IBeamCursor);

    m_blink.setInterval(std::chrono::milliseconds(530));
    connect(&m_blink, &QTimer::timeout, this, [this] {
        m_cursorOn = !m_cursorOn;
        if (m_cursorOn && --m_blinksLeft <= 0) {
            m_blink.stop();
        }
        updateCursor();
    });
    m_dragScroll.setInterval(std::chrono::milliseconds(40));
    connect(&m_dragScroll, &QTimer::timeout, this, [this] {
        const qreal outside = m_pointer.y() < 0 ? m_pointer.y() : std::max(0.0, m_pointer.y() - height());
        if (outside != 0) {
            scrollBy(std::clamp(outside / cellSize().height(), -5.0, 5.0) + (outside < 0 ? -1 : 1), false);
            extendSelection(m_pointer);
        }
    });
    m_scrollAnimation.setDuration(160);
    m_scrollAnimation.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_scrollAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { setTop(value.toReal()); });
    connect(&m_scrollAnimation, &QVariantAnimation::finished, this, [this] {
        // New output may have moved the end meanwhile.
        setTop(m_scrollsToEnd ? lowestTop() : m_scrollGoal);
    });
}

void TerminalView::setSession(TerminalSession *session)
{
    if (m_session == session) {
        return;
    }
    if (m_session) {
        m_session->screen().disconnect(this);
    }
    m_session = session;
    if (m_session) {
        connect(&m_session->screen(), &TerminalScreen::updated, this, &TerminalView::onUpdated);
        changeColors(m_painter.colors());
        updateGrid();
    }
    m_selection = {};
    m_match = {};
    m_atEnd = true;
    m_top = lowestTop();
    updateAll();
    Q_EMIT sessionChanged();
    Q_EMIT scrollChanged();
}

// Look

void TerminalView::setFontFamily(const QString &family)
{
    if (m_fontFamily != family) {
        m_fontFamily = family;
        updateMetrics();
        Q_EMIT fontChanged();
    }
}

void TerminalView::setFontSize(int size)
{
    size = std::clamp(size, TerminalSettings::MinimumFontSize, TerminalSettings::MaximumFontSize);
    if (m_fontSize != size) {
        m_fontSize = size;
        updateMetrics();
        Q_EMIT fontChanged();
    }
}

void TerminalView::setCursorShape(TerminalSettings::CursorShape shape)
{
    if (m_cursorShape != shape) {
        m_cursorShape = shape;
        updateCursor();
        Q_EMIT cursorShapeChanged();
    }
}

void TerminalView::setReducedMotion(bool reduced)
{
    if (m_reducedMotion != reduced) {
        m_reducedMotion = reduced;
        restartBlink();
        Q_EMIT reducedMotionChanged();
    }
}

void TerminalView::changeColors(const TerminalPainter::Colors &colors)
{
    m_painter.setColors(colors);
    if (TerminalScreen *current = screen()) {
        current->setReportedColors(colors.text, colors.fill);
    }
    updateAll();
}

void TerminalView::setDark(bool dark)
{
    auto colors = m_painter.colors();
    colors.dark = dark;
    changeColors(colors);
    Q_EMIT colorsChanged();
}

void TerminalView::setTextColor(const QColor &color)
{
    auto colors = m_painter.colors();
    colors.text = color.rgb();
    colors.matchText = color.rgb();
    changeColors(colors);
    Q_EMIT colorsChanged();
}

void TerminalView::setFillColorBehind(const QColor &color)
{
    auto colors = m_painter.colors();
    colors.fill = color.rgb();
    changeColors(colors);
    Q_EMIT colorsChanged();
}

void TerminalView::setAccentColor(const QColor &color)
{
    auto colors = m_painter.colors();
    colors.cursor = color.rgb();
    colors.selection = color.rgb();
    changeColors(colors);
    Q_EMIT colorsChanged();
}

void TerminalView::setAccentTextColor(const QColor &color)
{
    auto colors = m_painter.colors();
    colors.cursorText = color.rgb();
    colors.selectionText = color.rgb();
    changeColors(colors);
    Q_EMIT colorsChanged();
}

void TerminalView::setMatchColor(const QColor &color)
{
    auto colors = m_painter.colors();
    colors.match = color.rgb();
    changeColors(colors);
    Q_EMIT colorsChanged();
}

void TerminalView::updateMetrics()
{
    m_painter.setFont(m_fontFamily, m_fontSize, window() != nullptr ? window()->effectiveDevicePixelRatio() : 1);
    updateGrid();
    updateAll();
}

void TerminalView::updateGrid()
{
    if (!m_session || m_fontFamily.isEmpty() || width() < cellSize().width() || height() < cellSize().height()) {
        return;
    }
    const int columns =
        std::clamp(int(width() / cellSize().width()), TerminalScreen::MinimumColumns, TerminalScreen::MaximumColumns);
    const int rows =
        std::clamp(int(height() / cellSize().height()), TerminalScreen::MinimumRows, TerminalScreen::MaximumRows);
    m_session->resize(rows, columns);
    if (rows != m_rows || columns != m_columns) {
        m_rows = rows;
        m_columns = columns;
        Q_EMIT gridChanged();
    }
}

void TerminalView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        updateGrid();
        updateAll();
    }
}

void TerminalView::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) {
        updateMetrics();
    }
    QQuickPaintedItem::itemChange(change, value);
}

// Painting

void TerminalView::paint(QPainter *painter)
{
    const TerminalScreen *current = screen();
    if (current == nullptr || m_columns == 0) {
        return;
    }
    const qreal rowHeight = cellSize().height();
    const QRectF area = painter->hasClipping() ? painter->clipBoundingRect() : boundingRect();
    const auto first = std::max(qint64(m_top), qint64(std::floor(m_top + area.top() / rowHeight)));
    // Without the part of a row that is left below the last one.
    const auto last = std::min({current->endLine() - 1, qint64(std::ceil(m_top + area.bottom() / rowHeight)),
                                qint64(std::ceil(m_top)) + m_rows - 1});
    const qreal ratio = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1;
    // Whole pixels keep the text sharp while it moves.
    const auto yOf = [&](qint64 line) { return std::round((qreal(line) - m_top) * rowHeight * ratio) / ratio; };

    const std::vector<Range> matches =
        m_searchText.isEmpty() ? std::vector<Range>{} : terminal::findAll(*current, m_searchText, first, last);
    const bool cursorShown = current->cursorVisible() && m_session->running() && m_preedit.isEmpty();
    const QPoint cursor = current->cursor();
    const qint64 cursorLine = current->screenTop() + cursor.y();
    const TerminalScreen::CursorShape shape = effectiveCursorShape();

    for (qint64 number = first; number <= last; ++number) {
        std::vector<Highlight> highlights(std::size_t(m_columns), Highlight::None);
        const auto columnsIn = [&](const Range &range) {
            const int start = number > range.start.line ? 0 : number == range.start.line ? range.start.column : INT_MAX;
            const int end = number < range.end.line ? INT_MAX : number == range.end.line ? range.end.column : 0;
            return std::pair(std::min(start, m_columns), std::min(end, m_columns));
        };
        const auto mark = [&](const Range &range, Highlight highlight) {
            const auto [start, end] = columnsIn(range);
            for (int column = start; column < end; ++column) {
                highlights[std::size_t(column)] = highlight;
            }
        };
        for (const Range &match : matches) {
            mark(match, match == m_match ? Highlight::CurrentMatch : Highlight::Match);
        }
        mark(m_selection, Highlight::Selection);

        const terminal::Line &line = current->line(number);
        int cursorWidth = 1;
        if (number == cursorLine && std::size_t(cursor.x()) < line.cells.size() &&
            (line.cells[std::size_t(cursor.x())].flags & terminal::Wide) != 0) {
            cursorWidth = 2;
        }
        const bool cursorHere = cursorShown && number == cursorLine && cursor.x() < m_columns;
        if (cursorHere && hasActiveFocus() && m_cursorOn && shape == TerminalScreen::CursorShape::Block) {
            for (int column = cursor.x(); column < std::min(cursor.x() + cursorWidth, m_columns); ++column) {
                highlights[std::size_t(column)] = Highlight::Cursor;
            }
        }
        m_painter.paintLine(*painter, line, yOf(number), highlights,
                            m_link ? columnsIn(m_link->range) : std::pair(0, 0));
        if (cursorHere && (m_cursorOn || !hasActiveFocus())) {
            m_painter.paintCursor(*painter, {cursor.x() * cellSize().width(), yOf(number)}, shape, hasActiveFocus(),
                                  cursorWidth);
        }
    }
    if (!m_preedit.isEmpty()) {
        m_painter.paintPreedit(*painter, {cursor.x() * cellSize().width(), yOf(cursorLine)}, m_preedit);
    }
}

void TerminalView::updateAll()
{
    // Without an area, a later update of a row would replace this one.
    update(boundingRect().toAlignedRect());
}

void TerminalView::updateRow(qint64 line)
{
    const qreal rowHeight = cellSize().height();
    const qreal y = (qreal(line) - m_top) * rowHeight;
    if (y > -rowHeight && y < height()) {
        update(QRectF(0, y, width(), rowHeight).toAlignedRect());
    }
}

void TerminalView::onUpdated(int first, int last)
{
    const TerminalScreen *current = screen();
    checkSelection();
    const qint64 top = current->screenTop();
    const qint64 cursorLine = top + current->cursor().y();
    const bool scrolled = top != m_lastScreenTop;
    if (m_atEnd) {
        m_top = lowestTop();
    } else {
        m_top = std::clamp(m_top, qreal(current->alternateScreen() ? top : current->firstLine()), lowestTop());
        m_atEnd = m_top >= lowestTop();
    }
    if (scrolled || !m_searchText.isEmpty()) {
        updateAll();
    } else {
        for (int row = first; row <= last; ++row) {
            updateRow(top + row);
        }
        updateRow(m_cursorLine);
        updateRow(cursorLine);
    }
    m_lastScreenTop = top;
    if (m_cursorLine != cursorLine || scrolled) {
        m_cursorLine = cursorLine;
    }
    if (m_link) {
        updateLink(m_pointer, true);
    }
    // Shows the cursor while it moves, instead of hiding it at random.
    if (!m_cursorOn || m_blink.isActive() != (hasActiveFocus() && current->cursorBlinks() && !m_reducedMotion)) {
        restartBlink();
    }
    updateInputMethod(Qt::ImCursorRectangle);
    Q_EMIT scrollChanged();
}

// Scrolling

qreal TerminalView::lowestTop() const
{
    return screen() != nullptr ? qreal(screen()->screenTop()) : 0;
}

qreal TerminalView::scrollSize() const
{
    const TerminalScreen *current = screen();
    if (current == nullptr || current->alternateScreen()) {
        return 1;
    }
    return qreal(current->rows()) / qreal(current->endLine() - current->firstLine());
}

qreal TerminalView::scrollPosition() const
{
    const TerminalScreen *current = screen();
    if (current == nullptr || current->alternateScreen()) {
        return 0;
    }
    return (m_top - qreal(current->firstLine())) / qreal(current->endLine() - current->firstLine());
}

qreal TerminalView::goalTop() const
{
    return m_scrollAnimation.state() == QAbstractAnimation::Running ? m_scrollGoal : m_top;
}

void TerminalView::setTop(qreal top)
{
    const TerminalScreen *current = screen();
    if (current == nullptr) {
        return;
    }
    const qreal lowest = lowestTop();
    const qreal highest = current->alternateScreen() ? lowest : qreal(current->firstLine());
    const qreal valid = std::clamp(top, highest, lowest);
    if (valid == m_top) {
        return;
    }
    m_top = valid;
    m_atEnd = valid >= lowest;
    updateAll();
    Q_EMIT scrollChanged();
}

void TerminalView::scrollBy(qreal lines, bool smooth)
{
    const TerminalScreen *current = screen();
    if (current == nullptr) {
        return;
    }
    m_scrollGoal = std::clamp(goalTop() + lines, qreal(current->firstLine()), lowestTop());
    m_scrollsToEnd = m_scrollGoal >= lowestTop();
    m_scrollAnimation.stop();
    if (!smooth || m_reducedMotion) {
        setTop(m_scrollGoal);
        return;
    }
    m_scrollAnimation.setStartValue(m_top);
    m_scrollAnimation.setEndValue(m_scrollGoal);
    m_scrollAnimation.start();
}

void TerminalView::scrollTo(qreal position)
{
    if (const TerminalScreen *current = screen()) {
        m_scrollAnimation.stop();
        setTop(std::round(qreal(current->firstLine()) + position * qreal(current->endLine() - current->firstLine())));
    }
}

void TerminalView::scrollToEnd()
{
    m_scrollAnimation.stop();
    setTop(lowestTop());
}

void TerminalView::reveal(const Range &range)
{
    const auto line = qreal(range.start.line);
    const qreal top = goalTop();
    if (line < top || line >= top + m_rows) {
        scrollBy(std::round(line - m_rows / 2.0) - top, true);
    }
}

// Search

void TerminalView::setSearchText(const QString &text)
{
    if (m_searchText != text) {
        m_searchText = text;
        m_match = {};
        updateAll();
        Q_EMIT searchTextChanged();
    }
}

bool TerminalView::findNext(bool backwards)
{
    const TerminalScreen *current = screen();
    if (current == nullptr || m_searchText.isEmpty()) {
        return false;
    }
    const Position first{current->firstLine(), 0};
    const Position end{current->endLine(), 0};
    // The newest output is the most interesting, so a search begins there.
    Position from = backwards ? Position{qint64(goalTop()) + m_rows, 0} : Position{qint64(goalTop()), 0};
    if (!m_match.isEmpty()) {
        from = backwards ? m_match.start : m_match.end;
    }
    auto found = terminal::findNext(*current, m_searchText, from, backwards);
    if (!found) {
        found = terminal::findNext(*current, m_searchText, backwards ? end : first, backwards);
    }
    m_match = found.value_or(Range{});
    if (found) {
        reveal(*found);
    }
    updateAll();
    return found.has_value();
}

// Selection and clipboard

Position TerminalView::cellAt(QPointF point) const
{
    const TerminalScreen *current = screen();
    const auto line = qint64(std::floor(m_top + point.y() / cellSize().height()));
    return {std::clamp(line, current->firstLine(), current->endLine() - 1),
            std::clamp(int(std::floor(point.x() / cellSize().width())), 0, std::max(m_columns - 1, 0))};
}

Position TerminalView::borderAt(QPointF point) const
{
    Position position = cellAt(point);
    position.column = std::clamp(int(std::lround(point.x() / cellSize().width())), 0, m_columns);
    // Never between the halves of a wide character.
    const terminal::Line &line = screen()->line(position.line);
    if (std::size_t(position.column) < line.cells.size() &&
        (line.cells[std::size_t(position.column)].flags & terminal::WideTail) != 0) {
        ++position.column;
    }
    return position;
}

void TerminalView::setSelection(const Range &range)
{
    if (m_selection == range) {
        return;
    }
    const bool had = hasSelection();
    m_selection = range;
    m_selectionEnd = selectionEnd();
    updateAll();
    if (had != hasSelection()) {
        Q_EMIT selectionChanged();
    }
}

QString TerminalView::selectionEnd() const
{
    const TerminalScreen *current = screen();
    if (current == nullptr || m_selection.isEmpty()) {
        return {};
    }
    // Only the screen can change, and it holds no more lines than this.
    const Position start = std::max(m_selection.start, Position{m_selection.end.line - current->rows(), 0});
    return terminal::textOf(*current, {start, m_selection.end});
}

void TerminalView::checkSelection()
{
    if (m_selection.isEmpty() || m_selecting) {
        return;
    }
    // A selection must not cover text that the user never selected.
    if (m_selection.start.line < screen()->firstLine() || selectionEnd() != m_selectionEnd) {
        setSelection({});
    }
}

QString TerminalView::selectedText() const
{
    return screen() != nullptr && hasSelection() ? terminal::textOf(*screen(), m_selection) : QString();
}

void TerminalView::selectAll()
{
    if (const TerminalScreen *current = screen()) {
        const Range everything{{current->firstLine(), 0}, {current->endLine() - 1, m_columns}};
        setSelection(current->alternateScreen() ? Range{{current->screenTop(), 0}, everything.end} : everything);
    }
}

void TerminalView::copy()
{
    if (hasSelection()) {
        QGuiApplication::clipboard()->setText(selectedText());
    }
}

void TerminalView::paste()
{
    pasteText(QGuiApplication::clipboard()->text(), false);
}

void TerminalView::pasteText(const QString &text, bool confirmed)
{
    TerminalScreen *current = screen();
    if (current == nullptr || text.isEmpty() || !m_session->running()) {
        return;
    }
    if (!confirmed && terminal::hasLineBreak(text) && !current->bracketedPaste()) {
        Q_EMIT pasteNeedsConfirmation(text);
        return;
    }
    scrollToEnd();
    current->sendPaste(terminal::cleanPaste(text));
}

void TerminalView::startSelection(QPointF point)
{
    const Position cell = cellAt(point);
    switch (m_selectBy) {
    case SelectBy::Character: {
        const Position border = borderAt(point);
        m_anchor = {border, border};
        break;
    }
    case SelectBy::Word:
        m_anchor = terminal::wordAt(*screen(), cell);
        break;
    case SelectBy::Line:
        m_anchor = terminal::lineAt(*screen(), cell);
        break;
    }
    m_selecting = true;
    setSelection(m_anchor);
}

void TerminalView::extendSelection(QPointF point)
{
    Range unit;
    switch (m_selectBy) {
    case SelectBy::Character: {
        const Position border = borderAt(point);
        unit = {border, border};
        break;
    }
    case SelectBy::Word:
        unit = terminal::wordAt(*screen(), cellAt(point));
        break;
    case SelectBy::Line:
        unit = terminal::lineAt(*screen(), cellAt(point));
        break;
    }
    setSelection({std::min(m_anchor.start, unit.start), std::max(m_anchor.end, unit.end)});
}

// Links

QUrl TerminalView::linkAt(qreal x, qreal y) const
{
    if (screen() == nullptr || !contains({x, y})) {
        return {};
    }
    const auto link = terminal::linkAt(*screen(), cellAt({x, y}));
    return link ? link->url : QUrl();
}

void TerminalView::updateLink(QPointF point, bool active)
{
    const QUrl old = hoveredLink();
    const std::optional<terminal::Link> before = m_link;
    m_link =
        active && screen() != nullptr && contains(point) ? terminal::linkAt(*screen(), cellAt(point)) : std::nullopt;
    if (m_link.has_value() != before.has_value() || (m_link && m_link->range != before->range)) {
        setCursor(m_link ? Qt::PointingHandCursor : Qt::IBeamCursor);
        updateAll();
    }
    if (hoveredLink() != old) {
        Q_EMIT hoveredLinkChanged();
    }
}

// Cursor

TerminalScreen::CursorShape TerminalView::effectiveCursorShape() const
{
    using Shape = TerminalScreen::CursorShape;
    const Shape chosen = screen()->cursorShape();
    if (chosen != Shape::Default) {
        return chosen;
    }
    switch (m_cursorShape) {
    case TerminalSettings::Underline:
        return Shape::Underline;
    case TerminalSettings::Bar:
        return Shape::Bar;
    case TerminalSettings::Block:
        break;
    }
    return Shape::Block;
}

void TerminalView::restartBlink()
{
    const bool blinks = hasActiveFocus() && !m_reducedMotion && screen() != nullptr && screen()->cursorBlinks();
    m_cursorOn = true;
    m_blinksLeft = BlinksWhenIdle;
    if (blinks) {
        m_blink.start();
    } else {
        m_blink.stop();
    }
    updateCursor();
}

void TerminalView::updateCursor()
{
    if (const TerminalScreen *current = screen()) {
        updateRow(current->screenTop() + current->cursor().y());
    }
}

void TerminalView::focusInEvent(QFocusEvent *event)
{
    QQuickPaintedItem::focusInEvent(event);
    if (TerminalScreen *current = screen()) {
        current->sendFocus(true);
    }
    restartBlink();
}

void TerminalView::focusOutEvent(QFocusEvent *event)
{
    QQuickPaintedItem::focusOutEvent(event);
    if (TerminalScreen *current = screen()) {
        current->sendFocus(false);
    }
    updateLink({}, false);
    restartBlink();
}

// Keyboard

bool TerminalView::event(QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride && m_session && m_session->running() &&
        !isWindowShortcut(*static_cast<QKeyEvent *>(event))) {
        event->accept();
        return true;
    }
    return QQuickPaintedItem::event(event);
}

void TerminalView::keyPressEvent(QKeyEvent *event)
{
    TerminalScreen *current = screen();
    event->ignore();
    if (current == nullptr) {
        return;
    }
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const int key = event->key();
    if (key == Qt::Key_Control) {
        updateLink(m_pointer, true);
        return;
    }
    if (modifiers == Qt::ShiftModifier && !current->alternateScreen()) {
        const int page = std::max(m_rows - 1, 1);
        if (key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
            scrollBy(key == Qt::Key_PageUp ? -page : page, true);
            event->accept();
            return;
        }
        if (key == Qt::Key_Home || key == Qt::Key_End) {
            const auto everything = qreal(current->endLine() - current->firstLine());
            scrollBy(key == Qt::Key_Home ? -everything : everything, true);
            event->accept();
            return;
        }
    }
    if (key == Qt::Key_Menu || (key == Qt::Key_F10 && modifiers == Qt::ShiftModifier)) {
        const QPoint cursor = current->cursor();
        Q_EMIT contextMenuRequested(cursor.x() * cellSize().width(),
                                    (qreal(current->screenTop() + cursor.y() + 1) - m_top) * cellSize().height());
        event->accept();
        return;
    }
    if (!m_session->running()) {
        return;
    }
    if (key == Qt::Key_Insert && modifiers == Qt::ShiftModifier) {
        paste();
        event->accept();
        return;
    }
    if (current->sendKey(key, modifiers, event->text())) {
        scrollToEnd();
        restartBlink();
        event->accept();
    }
}

void TerminalView::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Control) {
        updateLink({}, false);
    }
    event->ignore();
}

void TerminalView::inputMethodEvent(QInputMethodEvent *event)
{
    m_preedit = event->preeditString();
    if (screen() != nullptr && m_session->running() && !event->commitString().isEmpty()) {
        screen()->sendText(terminal::cleanPaste(event->commitString()));
        scrollToEnd();
        restartBlink();
    }
    updateAll();
    event->accept();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    switch (query) {
    case Qt::ImEnabled:
        return m_session && m_session->running();
    case Qt::ImHints:
        return int(Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    case Qt::ImCursorRectangle:
        if (const TerminalScreen *current = screen()) {
            const QPoint cursor = current->cursor();
            return QRectF(QPointF(cursor.x() * cellSize().width(),
                                  (qreal(current->screenTop() + cursor.y()) - m_top) * cellSize().height()),
                          cellSize());
        }
        return QRectF();
    case Qt::ImFont:
        return m_painter.font();
    default:
        return QQuickPaintedItem::inputMethodQuery(query);
    }
}

// Mouse

QPoint TerminalView::screenCellAt(QPointF point) const
{
    const Position cell = cellAt(point);
    return {cell.column, int(std::max<qint64>(cell.line - screen()->screenTop(), 0))};
}

bool TerminalView::programWantsMouse(Qt::KeyboardModifiers modifiers) const
{
    return screen() != nullptr && m_session->running() && screen()->mouseMode() != TerminalScreen::MouseMode::None &&
           !modifiers.testFlag(Qt::ShiftModifier);
}

void TerminalView::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus(Qt::MouseFocusReason);
    if (screen() == nullptr) {
        return;
    }
    event->accept();
    const QPointF point = event->position();
    m_pointer = point;
    if (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {
        updateLink(point, true);
        m_pressedLink = hoveredLink();
        if (!m_pressedLink.isEmpty()) {
            return;
        }
    }
    if (programWantsMouse(event->modifiers())) {
        if (const int button = reportedButton(event->button()); button != 0) {
            m_reportedButtons |= 1U << unsigned(button);
            screen()->sendMouseMove(screenCellAt(point), event->modifiers());
            screen()->sendMouseButton(button, true, event->modifiers());
        }
        return;
    }
    if (event->button() == Qt::RightButton) {
        Q_EMIT contextMenuRequested(point.x(), point.y());
        return;
    }
    if (event->button() == Qt::MiddleButton) {
        const QClipboard *clipboard = QGuiApplication::clipboard();
        pasteText(clipboard->supportsSelection() ? clipboard->text(QClipboard::Selection) : selectedText(), false);
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QStyleHints *hints = QGuiApplication::styleHints();
    const bool again = m_lastClick.isValid() && m_lastClick.elapsed() < hints->mouseDoubleClickInterval() &&
                       (point - m_lastClickPoint).manhattanLength() < hints->startDragDistance();
    m_clicks = again ? m_clicks % 3 + 1 : 1;
    m_lastClick.start();
    m_lastClickPoint = point;
    if (event->modifiers().testFlag(Qt::ShiftModifier) && hasSelection() && m_clicks == 1) {
        m_selecting = true;
        extendSelection(point);
    } else {
        m_selectBy = m_clicks == 1 ? SelectBy::Character : m_clicks == 2 ? SelectBy::Word : SelectBy::Line;
        startSelection(point);
    }
    m_dragScroll.start();
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Qt sent the second press already, and mousePressEvent() counts them.
    event->accept();
}

void TerminalView::mouseMoveEvent(QMouseEvent *event)
{
    m_pointer = event->position();
    if (screen() == nullptr) {
        return;
    }
    if (m_reportedButtons != 0) {
        screen()->sendMouseMove(screenCellAt(m_pointer), event->modifiers());
    } else if (m_selecting) {
        extendSelection(m_pointer);
    }
}

void TerminalView::mouseReleaseEvent(QMouseEvent *event)
{
    m_dragScroll.stop();
    if (screen() == nullptr) {
        return;
    }
    if (!m_pressedLink.isEmpty()) {
        if (linkAt(event->position().x(), event->position().y()) == m_pressedLink) {
            Q_EMIT linkActivated(m_pressedLink);
        }
        m_pressedLink.clear();
        return;
    }
    const int button = reportedButton(event->button());
    if ((m_reportedButtons & (1U << unsigned(button))) != 0) {
        m_reportedButtons &= ~(1U << unsigned(button));
        screen()->sendMouseMove(screenCellAt(event->position()), event->modifiers());
        screen()->sendMouseButton(button, false, event->modifiers());
        return;
    }
    if (m_selecting && event->button() == Qt::LeftButton) {
        m_selecting = false;
        m_selectionEnd = selectionEnd();
        QClipboard *clipboard = QGuiApplication::clipboard();
        if (hasSelection() && clipboard->supportsSelection()) {
            clipboard->setText(selectedText(), QClipboard::Selection);
        }
    }
}

void TerminalView::mouseUngrabEvent()
{
    // Also comes without a release, for example when the window goes away.
    m_dragScroll.stop();
    m_pressedLink.clear();
    if (screen() == nullptr) {
        return;
    }
    if (std::exchange(m_selecting, false)) {
        m_selectionEnd = selectionEnd();
    }
    for (int button = 1; button <= 3; ++button) {
        if ((m_reportedButtons & (1U << unsigned(button))) != 0) {
            screen()->sendMouseButton(button, false, {});
        }
    }
    m_reportedButtons = 0;
}

void TerminalView::hoverMoveEvent(QHoverEvent *event)
{
    m_pointer = event->position();
    updateLink(m_pointer, event->modifiers().testFlag(Qt::ControlModifier));
    if (programWantsMouse(event->modifiers()) && screen()->mouseMode() == TerminalScreen::MouseMode::Move) {
        screen()->sendMouseMove(screenCellAt(m_pointer), event->modifiers());
    }
}

void TerminalView::hoverLeaveEvent(QHoverEvent * /*event*/)
{
    m_pointer = {-1, -1};
    updateLink({}, false);
}

void TerminalView::wheelEvent(QWheelEvent *event)
{
    TerminalScreen *current = screen();
    if (current == nullptr) {
        return;
    }
    event->accept();
    // A touchpad reports pixels, a wheel steps.
    const bool pixels = !event->pixelDelta().isNull();
    const qreal lines = pixels ? event->pixelDelta().y() / cellSize().height()
                               : qreal(event->angleDelta().y()) / WheelStep * LinesPerStep;
    const bool forProgram = programWantsMouse(event->modifiers());
    if (!forProgram && !current->alternateScreen()) {
        scrollBy(-lines, !pixels);
        return;
    }
    if (!m_session->running()) {
        return;
    }
    m_wheelRest += lines;
    const int whole = int(m_wheelRest);
    m_wheelRest -= whole;
    if (forProgram) {
        // One report for each step of the wheel. Programs multiply it.
        const int reports = pixels ? std::abs(whole) : (std::abs(whole) + LinesPerStep - 1) / LinesPerStep;
        for (int i = 0; i < reports; ++i) {
            current->sendMouseMove(screenCellAt(event->position()), event->modifiers());
            current->sendMouseButton(whole > 0 ? 4 : 5, true, event->modifiers());
        }
    } else {
        // Programs such as less understand arrow keys but do not ask for the mouse.
        for (int i = 0; i < std::abs(whole); ++i) {
            current->sendKey(whole > 0 ? Qt::Key_Up : Qt::Key_Down, {}, {});
        }
    }
}
