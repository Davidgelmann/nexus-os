#pragma once

#include "terminalpainter.h"
#include "terminalsession.h"
#include "terminalsettings.h"
#include "terminaltext.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QUrl>
#include <QVariantAnimation>

/// Shows a TerminalSession and passes keyboard, mouse and input method to it.
class TerminalView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(TerminalSession *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontChanged)
    Q_PROPERTY(
        TerminalSettings::CursorShape cursorShape READ cursorShape WRITE setCursorShape NOTIFY cursorShapeChanged)
    Q_PROPERTY(bool reducedMotion MEMBER m_reducedMotion WRITE setReducedMotion NOTIFY reducedMotionChanged)

    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY colorsChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY colorsChanged)
    /// Not drawn. The view is transparent where a program chose no colour.
    Q_PROPERTY(QColor fillColorBehind READ fillColorBehind WRITE setFillColorBehind NOTIFY colorsChanged)
    /// For the cursor, the selection and the current match.
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor accentTextColor READ accentTextColor WRITE setAccentTextColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor matchColor READ matchColor WRITE setMatchColor NOTIFY colorsChanged)

    Q_PROPERTY(int rows READ rows NOTIFY gridChanged)
    Q_PROPERTY(int columns READ columns NOTIFY gridChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    /// Text that is marked everywhere. See findNext().
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    /// For a scroll bar: the visible part and its place, both from 0 to 1.
    Q_PROPERTY(qreal scrollSize READ scrollSize NOTIFY scrollChanged)
    Q_PROPERTY(qreal scrollPosition READ scrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(bool atEnd READ atEnd NOTIFY scrollChanged)
    /// Address under the pointer while Ctrl is held.
    Q_PROPERTY(QUrl hoveredLink READ hoveredLink NOTIFY hoveredLinkChanged)

public:
    explicit TerminalView(QQuickItem *parent = nullptr);

    [[nodiscard]] TerminalSession *session() const { return m_session; }
    void setSession(TerminalSession *session);
    [[nodiscard]] QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &family);
    [[nodiscard]] int fontSize() const { return m_fontSize; }
    void setFontSize(int size);
    [[nodiscard]] TerminalSettings::CursorShape cursorShape() const { return m_cursorShape; }
    void setCursorShape(TerminalSettings::CursorShape shape);
    void setReducedMotion(bool reduced);

    [[nodiscard]] bool dark() const { return m_painter.colors().dark; }
    void setDark(bool dark);
    [[nodiscard]] QColor textColor() const { return QColor::fromRgb(m_painter.colors().text); }
    void setTextColor(const QColor &color);
    [[nodiscard]] QColor fillColorBehind() const { return QColor::fromRgb(m_painter.colors().fill); }
    void setFillColorBehind(const QColor &color);
    [[nodiscard]] QColor accentColor() const { return QColor::fromRgb(m_painter.colors().cursor); }
    void setAccentColor(const QColor &color);
    [[nodiscard]] QColor accentTextColor() const { return QColor::fromRgb(m_painter.colors().cursorText); }
    void setAccentTextColor(const QColor &color);
    [[nodiscard]] QColor matchColor() const { return QColor::fromRgb(m_painter.colors().match); }
    void setMatchColor(const QColor &color);

    [[nodiscard]] int rows() const { return m_rows; }
    [[nodiscard]] int columns() const { return m_columns; }
    [[nodiscard]] QSizeF cellSize() const { return m_painter.cellSize(); }
    [[nodiscard]] bool hasSelection() const { return !m_selection.isEmpty(); }
    [[nodiscard]] QString searchText() const { return m_searchText; }
    void setSearchText(const QString &text);
    [[nodiscard]] qreal scrollSize() const;
    [[nodiscard]] qreal scrollPosition() const;
    [[nodiscard]] bool atEnd() const { return m_atEnd; }
    [[nodiscard]] QUrl hoveredLink() const { return m_link ? m_link->url : QUrl(); }

    Q_INVOKABLE [[nodiscard]] QString selectedText() const;
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void copy();
    /// Asks with pasteNeedsConfirmation() if the text could run a command.
    Q_INVOKABLE void paste();
    Q_INVOKABLE void pasteText(const QString &text, bool confirmed);
    /// Goes to the next match, or the previous one, and starts over at the
    /// other end. Returns false if there is none.
    Q_INVOKABLE bool findNext(bool backwards);
    Q_INVOKABLE void scrollTo(qreal position);
    Q_INVOKABLE void scrollToEnd();
    /// Address at a point, or an empty one.
    Q_INVOKABLE [[nodiscard]] QUrl linkAt(qreal x, qreal y) const;

    void paint(QPainter *painter) override;
    [[nodiscard]] QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

Q_SIGNALS:
    void sessionChanged();
    void fontChanged();
    void cursorShapeChanged();
    void reducedMotionChanged();
    void colorsChanged();
    void gridChanged();
    void selectionChanged();
    void searchTextChanged();
    void scrollChanged();
    void hoveredLinkChanged();
    void pasteNeedsConfirmation(const QString &text);
    void linkActivated(const QUrl &url);
    void contextMenuRequested(qreal x, qreal y);

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    enum class SelectBy {
        Character,
        Word,
        Line,
    };

    [[nodiscard]] TerminalScreen *screen() const { return m_session ? &m_session->screen() : nullptr; }
    void changeColors(const TerminalPainter::Colors &colors);
    void updateMetrics();
    void updateGrid();
    void updateAll();
    void updateRow(qint64 line);
    void onUpdated(int first, int last);

    [[nodiscard]] qreal lowestTop() const;
    /// Where the view is, or will be after the animation.
    [[nodiscard]] qreal goalTop() const;
    void setTop(qreal top);
    void scrollBy(qreal lines, bool smooth);
    void reveal(const terminal::Range &range);

    [[nodiscard]] terminal::Position cellAt(QPointF point) const;
    /// The border between two cells that is nearest to a point.
    [[nodiscard]] terminal::Position borderAt(QPointF point) const;
    [[nodiscard]] QPoint screenCellAt(QPointF point) const;
    [[nodiscard]] bool programWantsMouse(Qt::KeyboardModifiers modifiers) const;
    void startSelection(QPointF point);
    void extendSelection(QPointF point);
    void setSelection(const terminal::Range &range);
    void checkSelection();
    [[nodiscard]] QString selectionEnd() const;
    void updateLink(QPointF point, bool active);

    [[nodiscard]] TerminalScreen::CursorShape effectiveCursorShape() const;
    void restartBlink();
    void updateCursor();

    QPointer<TerminalSession> m_session;
    TerminalPainter m_painter;
    QString m_fontFamily;
    int m_fontSize = 14;
    TerminalSettings::CursorShape m_cursorShape = TerminalSettings::Block;
    bool m_reducedMotion = false;
    int m_rows = 0;
    int m_columns = 0;

    // First visible line. It has a fraction while the view moves.
    qreal m_top = 0;
    bool m_atEnd = true;
    qreal m_wheelRest = 0;
    qreal m_scrollGoal = 0;
    bool m_scrollsToEnd = false;
    QVariantAnimation m_scrollAnimation;

    terminal::Range m_selection;
    terminal::Range m_anchor;
    SelectBy m_selectBy = SelectBy::Character;
    QString m_selectionEnd;
    bool m_selecting = false;
    QPointF m_pointer;
    QTimer m_dragScroll;
    QElapsedTimer m_lastClick;
    QPointF m_lastClickPoint;
    int m_clicks = 0;
    // Buttons that a program was told about, a bit for each.
    unsigned m_reportedButtons = 0;

    QString m_searchText;
    terminal::Range m_match;
    std::optional<terminal::Link> m_link;
    QUrl m_pressedLink;

    QTimer m_blink;
    int m_blinksLeft = 0;
    bool m_cursorOn = true;
    qint64 m_cursorLine = 0;
    qint64 m_lastScreenTop = 0;
    QString m_preedit;
};
