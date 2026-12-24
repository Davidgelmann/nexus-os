#include "searchquery.h"

#include <algorithm>
#include <array>

using namespace nexus;

namespace
{

/// Splits at spaces, punctuation and a capital letter inside a word, so that
/// "LibreOffice" has two words.
QStringList splitWords(const QString &text)
{
    QStringList words;
    QString word;
    bool previousLower = false;
    const auto finish = [&] {
        // Folding can leave nothing, for example of a lone accent.
        const QString folded = foldText(word);
        if (!folded.isEmpty()) {
            words.append(folded);
        }
        word.clear();
    };
    for (const QChar character : text) {
        const bool part = character.isLetterOrNumber() || character.isMark() || character.isSurrogate();
        if (!part || (previousLower && character.isUpper())) {
            finish();
        }
        if (part) {
            word += character;
        }
        previousLower = character.isLower();
    }
    finish();
    return words;
}

SearchQuery::Rank rankPart(const QString &text, const SearchTerms &terms, bool allowTypos)
{
    constexpr qsizetype shortestPart = 2;
    if (terms.name == text) {
        return SearchQuery::NameExact;
    }
    if (terms.name.startsWith(text)) {
        return SearchQuery::NameStart;
    }
    const auto startsWithText = [&text](const QString &word) { return word.startsWith(text); };
    if (std::any_of(terms.words.cbegin(), terms.words.cend(), startsWithText)) {
        return SearchQuery::WordStart;
    }
    if (text.size() >= shortestPart && terms.acronym.startsWith(text)) {
        return SearchQuery::Acronym;
    }
    if (terms.name.contains(text)) {
        return SearchQuery::NamePart;
    }
    SearchQuery::Rank best = SearchQuery::None;
    for (const QString &keyword : terms.keywords) {
        if (keyword == text) {
            return SearchQuery::KeywordExact;
        }
        const qsizetype position = keyword.indexOf(text);
        if (position == 0 || (position > 0 && !keyword[position - 1].isLetterOrNumber())) {
            best = std::max(best, SearchQuery::KeywordStart);
        } else if (position > 0 && text.size() > shortestPart) {
            best = std::max(best, SearchQuery::KeywordPart);
        }
    }
    if (best != SearchQuery::None || !allowTypos) {
        return best;
    }
    const auto isSlip = [&text](const QString &word) { return isTypo(text, word); };
    if (std::any_of(terms.words.cbegin(), terms.words.cend(), isSlip) || isSlip(terms.name)) {
        return SearchQuery::NameTypo;
    }
    return std::any_of(terms.keywords.cbegin(), terms.keywords.cend(), isSlip) ? SearchQuery::KeywordTypo
                                                                               : SearchQuery::None;
}

} // namespace

QString nexus::foldText(const QString &text)
{
    QString result = text.normalized(QString::NormalizationForm_KD);
    result.removeIf([](QChar character) { return character.isMark(); });
    return result.toCaseFolded().simplified();
}

bool nexus::isTypo(QStringView typed, QStringView word)
{
    constexpr qsizetype lengthForOne = 4;
    constexpr qsizetype lengthForTwo = 8;
    constexpr qsizetype longest = 40;
    if (typed.size() < lengthForOne || typed.size() > longest) {
        return false;
    }
    const int allowed = typed.size() < lengthForTwo ? 1 : 2;
    if (word.size() < typed.size() - allowed) {
        return false;
    }
    // Edit distance to every start of the word, one row for each typed letter.
    // Only cells near the diagonal can stay within the limit.
    const int typedSize = int(typed.size());
    const int width = std::min(int(word.size()), typedSize + allowed) + 1;
    constexpr int unreachable = 100;
    std::array<std::array<int, longest + 3>, 3> rows{};
    int *beforePrevious = rows[0].data();
    int *previous = rows[1].data();
    int *current = rows[2].data();
    const QChar *const typedText = typed.data();
    const QChar *const wordText = word.data();
    for (int column = 0; column < width; ++column) {
        previous[column] = column;
    }
    for (int row = 1; row <= typedSize; ++row) {
        const int first = std::max(1, row - allowed);
        const int last = std::min(width - 1, row + allowed);
        current[first - 1] = first == 1 ? row : unreachable;
        int least = current[first - 1];
        for (int column = first; column <= last; ++column) {
            const bool same = typedText[row - 1] == wordText[column - 1];
            int cost = previous[column - 1] + (same ? 0 : 1);
            cost = std::min(cost, current[column - 1] + 1);
            // The cell above lies outside the row before for the last column.
            if (column < row + allowed) {
                cost = std::min(cost, previous[column] + 1);
            }
            if (row > 1 && column > 1 && typedText[row - 1] == wordText[column - 2] &&
                typedText[row - 2] == wordText[column - 1]) {
                cost = std::min(cost, beforePrevious[column - 2] + 1);
            }
            current[column] = cost;
            least = std::min(least, cost);
        }
        if (least > allowed) {
            return false;
        }
        int *const oldest = beforePrevious;
        beforePrevious = previous;
        previous = current;
        current = oldest;
    }
    // The last row said that one of its cells is within the limit.
    return true;
}

SearchTerms SearchTerms::from(const QString &name, const QStringList &keywords)
{
    SearchTerms terms{.name = foldText(name), .words = splitWords(name), .acronym = {}, .keywords = {}};
    for (const QString &word : std::as_const(terms.words)) {
        terms.acronym += word.front();
    }
    for (const QString &keyword : keywords) {
        const QString folded = foldText(keyword);
        if (!folded.isEmpty() && !terms.keywords.contains(folded)) {
            terms.keywords.append(folded);
        }
    }
    return terms;
}

SearchQuery::SearchQuery(const QString &text)
    : m_text(foldText(text))
    , m_parts(m_text.split(u' ', Qt::SkipEmptyParts))
{
}

SearchQuery::Rank SearchQuery::rank(const SearchTerms &terms, bool allowTypos) const
{
    if (m_text.isEmpty()) {
        return None;
    }
    const Rank whole = rankPart(m_text, terms, allowTypos);
    if (whole != None || m_parts.size() < 2) {
        return whole;
    }
    // Several words may come in any order, but each one has to fit.
    Rank worst = NameExact;
    for (const QString &part : m_parts) {
        worst = std::min(worst, rankPart(part, terms, allowTypos));
        if (worst == None) {
            break;
        }
    }
    return worst;
}
