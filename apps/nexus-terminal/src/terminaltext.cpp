#include "terminaltext.h"

#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

using terminal::Line;
using terminal::Position;
using terminal::Range;

// A longer line is searched in parts, so output without line ends stays cheap.
constexpr qint64 MaximumWrappedLines = 256;

/// A line as the program wrote it, before it was wrapped.
struct LogicalLine {
    qint64 first = 0;
    qint64 last = 0;
    QString text;
    /// Where each UTF-16 unit of `text` is on the screen, and the end.
    std::vector<Position> positions;

    [[nodiscard]] Range range(qsizetype start, qsizetype end) const
    {
        // The next cell after the last character, which can be wide.
        Position after = positions[std::size_t(end)];
        if (end > start) {
            const Position lastCell = positions[std::size_t(end) - 1];
            if (after.line != lastCell.line) {
                // Two, because that character can be wide. The line ends here anyway.
                after = {lastCell.line, lastCell.column + 2};
            }
        }
        return {positions[std::size_t(start)], after};
    }
    [[nodiscard]] qsizetype indexOf(Position position) const
    {
        const auto found = std::ranges::upper_bound(positions, position);
        return found == positions.begin() ? 0 : qsizetype(found - positions.begin()) - 1;
    }
};

LogicalLine logicalLine(const TerminalScreen &screen, qint64 number)
{
    LogicalLine result;
    result.first = number;
    // Fixed borders, so that a very long line is always cut at the same places.
    while (result.first > screen.firstLine() && result.first % MaximumWrappedLines != 0 &&
           screen.line(result.first - 1).wrapped) {
        --result.first;
    }
    result.last = result.first;
    for (qint64 current = result.first;; ++current) {
        const Line &line = screen.line(current);
        const int columns = line.wrapped ? std::max(int(line.cells.size()), 1) : int(line.cells.size());
        for (int column = 0; column < columns; ++column) {
            // Nearly all cells are like this, and a search visits millions.
            const terminal::Cell *simple =
                std::size_t(column) < line.cells.size() ? &line.cells[std::size_t(column)] : nullptr;
            if (simple != nullptr && simple->character != 0 && simple->character < 0x300 && simple->marks == 0) {
                result.text += QChar(char16_t(simple->character));
                result.positions.push_back({current, column});
                continue;
            }
            const QString cell = line.cellText(column);
            result.text += cell;
            result.positions.insert(result.positions.end(), std::size_t(cell.size()), {current, column});
        }
        result.last = current;
        const bool more = line.wrapped && current + 1 < screen.endLine() && (current + 1) % MaximumWrappedLines != 0;
        if (!more) {
            result.positions.push_back({current, columns});
            return result;
        }
    }
}

enum class CharacterClass {
    Word,
    Space,
    Other,
};

CharacterClass classOf(QChar character)
{
    if (character.isSpace()) {
        return CharacterClass::Space;
    }
    // Signs that belong to paths, addresses and options.
    if (character.isLetterOrNumber() || character.isMark() || character.isSurrogate() ||
        u"_-./~:@%+=&?#"_s.contains(character)) {
        return CharacterClass::Word;
    }
    return CharacterClass::Other;
}

// "See https://example.org/a_(b)." ends with the bracket.
qsizetype linkLength(QStringView link)
{
    // Counted once, because output can contain a link of thousands of brackets.
    qsizetype round = link.count(u')') - link.count(u'(');
    qsizetype square = link.count(u']') - link.count(u'[');
    while (!link.isEmpty()) {
        const QChar last = link.back();
        if (last == u')' && round > 0) {
            --round;
        } else if (last == u']' && square > 0) {
            --square;
        } else if (!u".,;:!?'*"_s.contains(last)) {
            break;
        }
        link.chop(1);
    }
    return link.size();
}

std::vector<Range> matchesIn(const LogicalLine &line, const QString &text)
{
    std::vector<Range> result;
    for (qsizetype at = line.text.indexOf(text, 0, Qt::CaseInsensitive); at >= 0;
         at = line.text.indexOf(text, at + text.size(), Qt::CaseInsensitive)) {
        result.push_back(line.range(at, at + text.size()));
    }
    return result;
}

} // namespace

QString terminal::textOf(const TerminalScreen &screen, const Range &range)
{
    QString result;
    const qint64 last = std::min(range.end.line, screen.endLine() - 1);
    for (qint64 number = std::max(range.start.line, screen.firstLine()); number <= last; ++number) {
        const Line &line = screen.line(number);
        const int start = number == range.start.line ? range.start.column : 0;
        const int end =
            number == range.end.line ? std::min(range.end.column, int(line.cells.size())) : int(line.cells.size());
        QString text;
        for (int column = start; column < end; ++column) {
            text += line.cellText(column);
        }
        if (!line.wrapped) {
            while (text.endsWith(u' ')) {
                text.chop(1);
            }
        }
        result += text;
        if (number < last && !line.wrapped) {
            result += u'\n';
        }
    }
    return result;
}

terminal::Range terminal::wordAt(const TerminalScreen &screen, Position position)
{
    const LogicalLine line = logicalLine(screen, position.line);
    qsizetype start = line.indexOf(position);
    if (start >= line.text.size()) {
        return {position, position};
    }
    const CharacterClass wanted = classOf(line.text.at(start));
    qsizetype end = start + 1;
    while (start > 0 && classOf(line.text.at(start - 1)) == wanted) {
        --start;
    }
    while (end < line.text.size() && classOf(line.text.at(end)) == wanted) {
        ++end;
    }
    return line.range(start, end);
}

terminal::Range terminal::lineAt(const TerminalScreen &screen, Position position)
{
    const LogicalLine line = logicalLine(screen, position.line);
    return {{line.first, 0}, {line.last, screen.columns()}};
}

std::optional<terminal::Link> terminal::linkAt(const TerminalScreen &screen, Position position)
{
    static const QRegularExpression Address(uR"(\bhttps?://[^\s<>"`{}|\\^]+)"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    const LogicalLine line = logicalLine(screen, position.line);
    const qsizetype index = line.indexOf(position);
    auto matches = Address.globalMatch(line.text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const qsizetype length = linkLength(match.capturedView());
        if (index < match.capturedStart() || index >= match.capturedStart() + length) {
            continue;
        }
        const QUrl url(line.text.sliced(match.capturedStart(), length), QUrl::StrictMode);
        if (!url.isValid() || url.host().isEmpty()) {
            return std::nullopt;
        }
        return Link{.range = line.range(match.capturedStart(), match.capturedStart() + length), .url = url};
    }
    return std::nullopt;
}

std::vector<terminal::Range> terminal::findAll(const TerminalScreen &screen, const QString &text, qint64 first,
                                               qint64 last)
{
    std::vector<Range> result;
    if (text.isEmpty()) {
        return result;
    }
    for (qint64 number = std::max(first, screen.firstLine()); number <= last && number < screen.endLine();) {
        const LogicalLine line = logicalLine(screen, number);
        const std::vector<Range> matches = matchesIn(line, text);
        result.insert(result.end(), matches.begin(), matches.end());
        number = line.last + 1;
    }
    return result;
}

std::optional<terminal::Range> terminal::findNext(const TerminalScreen &screen, const QString &text, Position position,
                                                  bool backwards)
{
    if (text.isEmpty()) {
        return std::nullopt;
    }
    qint64 number = std::clamp(position.line, screen.firstLine(), screen.endLine() - 1);
    while (number >= screen.firstLine() && number < screen.endLine()) {
        const LogicalLine line = logicalLine(screen, number);
        const std::vector<Range> matches = matchesIn(line, text);
        if (backwards) {
            const auto found = std::find_if(matches.rbegin(), matches.rend(),
                                            [&](const Range &match) { return match.start < position; });
            if (found != matches.rend()) {
                return *found;
            }
            number = line.first - 1;
        } else {
            const auto found =
                std::ranges::find_if(matches, [&](const Range &match) { return match.start >= position; });
            if (found != matches.end()) {
                return *found;
            }
            number = line.last + 1;
        }
    }
    return std::nullopt;
}
