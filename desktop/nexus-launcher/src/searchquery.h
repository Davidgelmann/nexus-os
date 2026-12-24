#pragma once

#include <QString>
#include <QStringList>

namespace nexus
{

/// Text without case and accents, for comparing.
[[nodiscard]] QString foldText(const QString &text);

/// What can be searched in one item, prepared once so that typing stays fast.
struct SearchTerms {
    QString name;
    QStringList words;
    QString acronym;
    /// Keywords, the generic name and other names, folded.
    QStringList keywords;

    static SearchTerms from(const QString &name, const QStringList &keywords);
};

/// Text that the user typed, compared with many items.
class SearchQuery
{
public:
    /// How well an item matches. A higher one always comes first.
    enum Rank {
        None = 0,
        KeywordTypo,
        NameTypo,
        KeywordPart,
        KeywordStart,
        KeywordExact,
        NamePart,
        Acronym,
        WordStart,
        NameStart,
        NameExact,
    };

    explicit SearchQuery(const QString &text);

    [[nodiscard]] bool isEmpty() const { return m_text.isEmpty(); }
    [[nodiscard]] Rank rank(const SearchTerms &terms, bool allowTypos = true) const;

private:
    QString m_text;
    QStringList m_parts;
};

/// True if `typed` is the start of `word` apart from a small slip: one edit
/// from four letters on, two from eight. Swapped letters are one edit.
[[nodiscard]] bool isTypo(QStringView typed, QStringView word);

} // namespace nexus
