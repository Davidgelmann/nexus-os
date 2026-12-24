#include "terminalpainter.h"

#include <QFontMetricsF>
#include <QGlyphRun>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <initializer_list>

using terminal::Cell;
using terminal::ColorPalette;

namespace
{

// Drawn as rectangles, because the ones in a font leave gaps between cells.
bool isBlockElement(char32_t character)
{
    return character >= 0x2580 && character <= 0x259f;
}

// These and the arrows of Powerline have to match the fill of their neighbour.
bool isShape(char32_t character)
{
    return isBlockElement(character) || (character >= 0xe0b0 && character <= 0xe0d4);
}

void paintBlockElement(QPainter &painter, const QRectF &cell, char32_t character, QRgb color)
{
    const auto fill = [&](qreal left, qreal top, qreal right, qreal bottom) {
        const QPointF from(cell.left() + std::round(left * cell.width()), cell.top() + std::round(top * cell.height()));
        const QPointF to(cell.left() + std::round(right * cell.width()),
                         cell.top() + std::round(bottom * cell.height()));
        painter.fillRect(QRectF(from, to), QColor::fromRgba(color));
    };
    const int index = int(character) - 0x2580;
    if (index == 0) {
        fill(0, 0, 1, 0.5);
    } else if (index <= 8) {
        fill(0, 1 - index / 8.0, 1, 1);
    } else if (index <= 0x0f) {
        fill(0, 0, (0x10 - index) / 8.0, 1);
    } else if (index == 0x10) {
        fill(0.5, 0, 1, 1);
    } else if (index <= 0x13) {
        QColor shade = QColor::fromRgba(color);
        shade.setAlphaF(float(index - 0x10) * 0.25F);
        painter.fillRect(cell, shade);
    } else if (index == 0x14) {
        fill(0, 0, 1, 0.125);
    } else if (index == 0x15) {
        fill(0.875, 0, 1, 1);
    } else {
        // Upper left 1, upper right 2, lower left 4, lower right 8.
        constexpr std::array<int, 10> Quadrants{4, 8, 1, 13, 9, 7, 11, 2, 6, 14};
        const int parts = Quadrants[std::size_t(index - 0x16)];
        for (int part = 0; part < 4; ++part) {
            if ((parts & (1 << part)) != 0) {
                const qreal left = (part % 2) * 0.5;
                const qreal top = part >= 2 ? 0.5 : 0.0;
                fill(left, top, left + 0.5, top + 0.5);
            }
        }
    }
}

} // namespace

void TerminalPainter::setFont(const QString &family, int pixelSize, qreal pixelRatio)
{
    QFont font(family);
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(pixelSize);
    font.setKerning(false);
    for (std::size_t i = 0; i < m_faces.size(); ++i) {
        Face &face = m_faces[i];
        face.font = font;
        face.font.setBold((i & 1U) != 0);
        face.font.setItalic((i & 2U) != 0);
        face.raw = QRawFont::fromFont(face.font);
        face.glyphs.clear();
    }
    const QFontMetricsF metrics(font);
    const auto toPixels = [pixelRatio](qreal value) { return std::round(value * pixelRatio) / pixelRatio; };
    m_ascent = toPixels(metrics.ascent());
    m_cell = {std::max(toPixels(metrics.horizontalAdvance(u'0')), 1.0),
              std::max(m_ascent + std::ceil(metrics.descent() * pixelRatio) / pixelRatio, 1.0)};
    m_lineWidth = std::max(toPixels(pixelSize / 14.0), 1.0 / pixelRatio);
}

quint32 TerminalPainter::glyph(int face, char32_t character)
{
    Face &entry = m_faces[std::size_t(face)];
    const auto known = entry.glyphs.constFind(character);
    if (known != entry.glyphs.cend()) {
        return *known;
    }
    const QList<quint32> found = entry.raw.glyphIndexesForString(QString::fromUcs4(&character, 1));
    const quint32 index = found.size() == 1 ? found.constFirst() : 0;
    entry.glyphs.insert(character, index);
    return index;
}

std::pair<QRgb, QRgb> TerminalPainter::cellColors(const Cell &cell, Highlight highlight) const
{
    const ColorPalette palette(m_colors.dark);
    switch (highlight) {
    case Highlight::Cursor:
        return {m_colors.cursorText, m_colors.cursor};
    case Highlight::Selection:
    case Highlight::CurrentMatch:
        return {m_colors.selectionText, m_colors.selection};
    case Highlight::Match:
        return {m_colors.matchText, m_colors.match};
    case Highlight::None:
        break;
    }
    QRgb text = 0;
    QRgb fill = 0;
    if ((cell.flags & terminal::Reverse) != 0) {
        text = palette.fill(cell.fill, m_colors.fill);
        fill = palette.text(cell.text, m_colors.text);
    } else {
        text =
            isShape(cell.character) ? palette.fill(cell.text, m_colors.text) : palette.text(cell.text, m_colors.text);
        fill = palette.fill(cell.fill, m_colors.fill);
    }
    // A program that uses the same colour twice wants to hide the text.
    if (cell.text != cell.fill || cell.text.kind == terminal::CellColor::Kind::Default) {
        if (!isShape(cell.character)) {
            text = ColorPalette::readable(
                text, fill, fill == m_colors.fill ? ColorPalette::ContrastOnPane : ColorPalette::ContrastOnColor);
        }
    }
    return {text, fill};
}

void TerminalPainter::flush(QPainter &painter, GlyphRun &run) const
{
    if (!run.glyphs.isEmpty()) {
        QGlyphRun glyphs;
        glyphs.setRawFont(m_faces[std::size_t(run.face)].raw);
        glyphs.setGlyphIndexes(run.glyphs);
        glyphs.setPositions(run.positions);
        painter.setPen(QColor::fromRgba(run.color));
        painter.drawGlyphRun({}, glyphs);
    }
    run.glyphs.clear();
    run.positions.clear();
}

void TerminalPainter::paintText(QPainter &painter, const QRectF &cell, const QString &text, int face, QRgb color) const
{
    // Another font supplies this character, so it may not fit the grid.
    const QFont &font = m_faces[std::size_t(face)].font;
    const qreal width = QFontMetricsF(font).horizontalAdvance(text);
    painter.save();
    painter.setFont(font);
    painter.setPen(QColor::fromRgba(color));
    painter.translate(cell.left(), cell.top() + m_ascent);
    if (width > cell.width() + 0.5) {
        painter.scale(cell.width() / width, 1);
    } else {
        painter.translate((cell.width() - width) / 2, 0);
    }
    painter.drawText(QPointF(0, 0), text);
    painter.restore();
}

void TerminalPainter::paintDecoration(QPainter &painter, const QRectF &cell, std::uint16_t flags, QRgb color) const
{
    const QColor paint = QColor::fromRgba(color);
    const qreal base = cell.top() + std::min(m_ascent + 2 * m_lineWidth, cell.height() - m_lineWidth);
    if ((flags & (terminal::UnderlineSingle | terminal::UnderlineDouble)) != 0) {
        painter.fillRect(QRectF(cell.left(), base, cell.width(), m_lineWidth), paint);
    }
    if ((flags & terminal::UnderlineDouble) != 0) {
        painter.fillRect(QRectF(cell.left(), base - 2 * m_lineWidth, cell.width(), m_lineWidth), paint);
    }
    if ((flags & terminal::UnderlineCurly) != 0) {
        const qreal step = cell.width() / 4;
        QPainterPath wave(QPointF(cell.left(), base));
        wave.quadTo(cell.left() + step, base - 3 * m_lineWidth, cell.left() + 2 * step, base);
        wave.quadTo(cell.left() + 3 * step, base + 3 * m_lineWidth, cell.right(), base);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.strokePath(wave, QPen(paint, m_lineWidth));
        painter.restore();
    }
    if ((flags & terminal::Strike) != 0) {
        painter.fillRect(QRectF(cell.left(), cell.top() + std::round(m_ascent * 0.68), cell.width(), m_lineWidth),
                         paint);
    }
}

void TerminalPainter::paintLine(QPainter &painter, const terminal::Line &line, qreal y,
                                const std::vector<Highlight> &highlights, std::pair<int, int> underlined)
{
    static constexpr Cell Empty;
    const int columns = int(highlights.size());
    const auto cellAt = [&line](int column) -> const Cell & {
        return std::size_t(column) < line.cells.size() ? line.cells[std::size_t(column)] : Empty;
    };

    // Fills first, so that wide or slanted characters are not cut off.
    int start = 0;
    QRgb pending = m_colors.fill;
    for (int column = 0; column <= columns; ++column) {
        const QRgb fill =
            column < columns ? cellColors(cellAt(column), highlights[std::size_t(column)]).second : m_colors.fill;
        if (fill != pending || column == columns) {
            if (pending != m_colors.fill) {
                painter.fillRect(QRectF(start * m_cell.width(), y, (column - start) * m_cell.width(), m_cell.height()),
                                 QColor::fromRgba(pending));
            }
            start = column;
            pending = fill;
        }
    }

    GlyphRun run;
    const int end = std::min(columns, int(line.cells.size()));
    for (int column = 0; column < end; ++column) {
        const Cell &cell = cellAt(column);
        if ((cell.flags & (terminal::Conceal | terminal::WideTail)) != 0) {
            continue;
        }
        const QRgb color = cellColors(cell, highlights[std::size_t(column)]).first;
        const int width = (cell.flags & terminal::Wide) != 0 ? 2 : 1;
        const QRectF area(column * m_cell.width(), y, width * m_cell.width(), m_cell.height());
        auto flags = cell.flags;
        if (column >= underlined.first && column < underlined.second) {
            flags |= terminal::UnderlineSingle;
        }
        constexpr unsigned Decorations =
            terminal::UnderlineSingle | terminal::UnderlineDouble | terminal::UnderlineCurly | terminal::Strike;
        if ((flags & Decorations) != 0) {
            paintDecoration(painter, area, flags, color);
        }
        if (cell.character == 0 || cell.character == U' ') {
            continue;
        }
        if (isBlockElement(cell.character)) {
            paintBlockElement(painter, area, cell.character, color);
            continue;
        }
        const int face = ((cell.flags & terminal::Bold) != 0 ? 1 : 0) + ((cell.flags & terminal::Italic) != 0 ? 2 : 0);
        const quint32 index = width == 1 && cell.marks == 0 ? glyph(face, cell.character) : 0;
        if (index == 0) {
            paintText(painter, area, line.cellText(column), face, color);
            continue;
        }
        if (run.face != face || run.color != color) {
            flush(painter, run);
            run.face = face;
            run.color = color;
        }
        run.glyphs.append(index);
        run.positions.append(QPointF(area.left(), y + m_ascent));
    }
    flush(painter, run);
}

void TerminalPainter::paintCursor(QPainter &painter, QPointF position, TerminalScreen::CursorShape shape, bool focused,
                                  int width)
{
    const QRectF cell(position, QSizeF(width * m_cell.width(), m_cell.height()));
    const QColor color = QColor::fromRgba(m_colors.cursor);
    const qreal thickness = 2 * m_lineWidth;
    if (!focused) {
        for (const QRectF &side : {QRectF(cell.left(), cell.top(), cell.width(), m_lineWidth),
                                   QRectF(cell.left(), cell.bottom() - m_lineWidth, cell.width(), m_lineWidth),
                                   QRectF(cell.left(), cell.top(), m_lineWidth, cell.height()),
                                   QRectF(cell.right() - m_lineWidth, cell.top(), m_lineWidth, cell.height())}) {
            painter.fillRect(side, color);
        }
    } else if (shape == TerminalScreen::CursorShape::Underline) {
        painter.fillRect(QRectF(cell.left(), cell.bottom() - thickness, cell.width(), thickness), color);
    } else if (shape == TerminalScreen::CursorShape::Bar) {
        painter.fillRect(QRectF(cell.left(), cell.top(), thickness, cell.height()), color);
    }
}

qreal TerminalPainter::paintPreedit(QPainter &painter, QPointF position, const QString &text)
{
    const qreal width = QFontMetricsF(m_faces[0].font).horizontalAdvance(text);
    const QRectF area(position, QSizeF(width, m_cell.height()));
    painter.fillRect(area, QColor::fromRgba(m_colors.fill));
    painter.setFont(m_faces[0].font);
    painter.setPen(QColor::fromRgba(m_colors.text));
    painter.drawText(position + QPointF(0, m_ascent), text);
    painter.fillRect(QRectF(area.left(), area.bottom() - m_lineWidth, width, m_lineWidth),
                     QColor::fromRgba(m_colors.cursor));
    return width;
}
