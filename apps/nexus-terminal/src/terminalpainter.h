#pragma once

#include "terminalscreen.h"

#include <QFont>
#include <QHash>
#include <QPainter>
#include <QRawFont>

#include <array>
#include <vector>

/// Draws lines of a terminal on a fixed grid.
class TerminalPainter
{
public:
    enum class Highlight : std::uint8_t {
        None,
        Match,
        CurrentMatch,
        Selection,
        Cursor,
    };

    struct Colors {
        QRgb text = 0xff000000;
        /// What is behind the text. It is not drawn, because the pane of glass
        /// below is, but text and reversed cells need to know it.
        QRgb fill = 0xffffffff;
        QRgb cursor = 0xff000000;
        QRgb cursorText = 0xffffffff;
        QRgb selection = 0xff000000;
        QRgb selectionText = 0xffffffff;
        QRgb match = 0xffcccccc;
        QRgb matchText = 0xff000000;
        bool dark = false;

        bool operator==(const Colors &) const = default;
    };

    /// `pixelRatio` keeps the borders of cells on whole pixels.
    void setFont(const QString &family, int pixelSize, qreal pixelRatio);
    void setColors(const Colors &colors) { m_colors = colors; }
    [[nodiscard]] const Colors &colors() const { return m_colors; }
    [[nodiscard]] QSizeF cellSize() const { return m_cell; }
    [[nodiscard]] QFont font() const { return m_faces[0].font; }

    /// `highlights` has one entry for each column that is drawn. The cells of
    /// `underlined`, a first and an end column, belong to a link.
    void paintLine(QPainter &painter, const terminal::Line &line, qreal y, const std::vector<Highlight> &highlights,
                   std::pair<int, int> underlined);
    void paintCursor(QPainter &painter, QPointF position, TerminalScreen::CursorShape shape, bool focused, int width);
    /// Text that an input method has not finished yet. Returns its width.
    qreal paintPreedit(QPainter &painter, QPointF position, const QString &text);

private:
    struct Face {
        QFont font;
        QRawFont raw;
        QHash<char32_t, quint32> glyphs;
    };
    /// Neighbouring characters that can be drawn at once.
    struct GlyphRun {
        QList<quint32> glyphs;
        QList<QPointF> positions;
        int face = 0;
        QRgb color = 0;
    };

    [[nodiscard]] quint32 glyph(int face, char32_t character);
    [[nodiscard]] std::pair<QRgb, QRgb> cellColors(const terminal::Cell &cell, Highlight highlight) const;
    void flush(QPainter &painter, GlyphRun &run) const;
    void paintText(QPainter &painter, const QRectF &cell, const QString &text, int face, QRgb color) const;
    void paintDecoration(QPainter &painter, const QRectF &cell, std::uint16_t flags, QRgb color) const;

    std::array<Face, 4> m_faces;
    Colors m_colors;
    QSizeF m_cell{8, 16};
    qreal m_ascent = 12;
    qreal m_lineWidth = 1;
};
