#pragma once

#include "terminalscreen.h"

#include <QString>
#include <QUrl>

#include <compare>
#include <optional>
#include <vector>

/// Finds and reads text on a TerminalScreen: words, lines, links and matches.
namespace terminal
{

struct Position {
    /// Number of a line as in TerminalScreen::line().
    qint64 line = 0;
    int column = 0;

    auto operator<=>(const Position &) const = default;
};

/// From `start` up to, but without, `end`.
struct Range {
    Position start;
    Position end;

    [[nodiscard]] bool isEmpty() const { return start >= end; }
    bool operator==(const Range &) const = default;
};

struct Link {
    Range range;
    QUrl url;
};

/// Text of a range. Lines that were only wrapped are joined.
[[nodiscard]] QString textOf(const TerminalScreen &screen, const Range &range);
/// The word, or the group of the same signs, at a position.
[[nodiscard]] Range wordAt(const TerminalScreen &screen, Position position);
/// The whole line at a position, over all lines it was wrapped to.
[[nodiscard]] Range lineAt(const TerminalScreen &screen, Position position);
/// The http or https address at a position.
[[nodiscard]] std::optional<Link> linkAt(const TerminalScreen &screen, Position position);

/// All matches that start in the lines from `first` to `last`. Upper and lower
/// case are the same.
[[nodiscard]] std::vector<Range> findAll(const TerminalScreen &screen, const QString &text, qint64 first, qint64 last);
/// The last match before `position`, or the first one at or after it.
[[nodiscard]] std::optional<Range> findNext(const TerminalScreen &screen, const QString &text, Position position,
                                            bool backwards);

} // namespace terminal
