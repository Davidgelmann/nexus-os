#include "pastefilter.h"

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype MaximumTitleLength = 200;

} // namespace

QString terminal::cleanPaste(const QString &text)
{
    QString result;
    result.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar character = text.at(i);
        if (character == u'\r' || character == u'\n' || character == QChar::LineSeparator ||
            character == QChar::ParagraphSeparator) {
            if (character == u'\r' && i + 1 < text.size() && text.at(i + 1) == u'\n') {
                ++i;
            }
            result += u'\r';
        } else if (character == u'\t' || character.category() != QChar::Other_Control) {
            result += character;
        }
    }
    return result;
}

bool terminal::hasLineBreak(const QString &text)
{
    return cleanPaste(text).contains(u'\r');
}

QString terminal::cleanTitle(const QString &text)
{
    QString result;
    for (const QChar character : text) {
        switch (character.category()) {
        case QChar::Other_Control:
        case QChar::Separator_Line:
        case QChar::Separator_Paragraph:
            result += u' ';
            break;
        case QChar::Other_Format: // Among them the ones that reverse the direction of text.
        case QChar::Other_NotAssigned:
        case QChar::Other_PrivateUse:
            break;
        default:
            result += character;
        }
    }
    result = result.simplified();
    if (result.size() > MaximumTitleLength) {
        qsizetype length = MaximumTitleLength - 1;
        if (result.at(length - 1).isHighSurrogate()) {
            --length;
        }
        result = result.first(length) + u'…';
    }
    return result;
}
