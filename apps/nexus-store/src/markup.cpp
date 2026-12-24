#include "markup.h"

#include <QVariantMap>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype maximumLength = 20000;
constexpr qsizetype maximumBlocks = 200;

void append(QVariantList &blocks, const QString &kind, const QString &text)
{
    const QString plain = text.simplified();
    if (!plain.isEmpty() && blocks.size() < maximumBlocks) {
        blocks.append(QVariantMap{{u"kind"_s, kind}, {u"text"_s, plain}});
    }
}

QVariantList plainBlocks(const QString &text)
{
    QVariantList blocks;
    const auto paragraphs = QString(text).remove(u'\r').split(u"\n\n"_s, Qt::SkipEmptyParts);
    for (const QString &paragraph : paragraphs) {
        append(blocks, u"paragraph"_s, paragraph);
    }
    return blocks;
}

} // namespace

QVariantList markup::blocks(const QString &description)
{
    const QString source = description.left(maximumLength);
    if (!source.contains(u'<')) {
        return plainBlocks(source);
    }

    QVariantList blocks;
    QXmlStreamReader reader("<description>"_L1 + source + "</description>"_L1);
    QString text;
    bool numbered = false;
    int number = 0;
    const auto flush = [&](const QString &kind) {
        append(blocks, kind, text);
        text.clear();
    };
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
        case QXmlStreamReader::Characters:
            text += reader.text();
            break;
        case QXmlStreamReader::StartElement:
            if (reader.name() == "p"_L1 || reader.name() == "li"_L1) {
                flush(u"paragraph"_s);
            } else if (reader.name() == "ul"_L1 || reader.name() == "ol"_L1) {
                flush(u"paragraph"_s);
                numbered = reader.name() == "ol"_L1;
                number = 0;
            }
            break;
        case QXmlStreamReader::EndElement:
            if (reader.name() == "p"_L1) {
                flush(u"paragraph"_s);
            } else if (reader.name() == "li"_L1) {
                ++number;
                flush(numbered ? QString::number(number) + u'.' : u"bullet"_s);
            }
            break;
        default:
            break;
        }
    }
    // Also reached for broken markup, where the text read so far is still good.
    flush(u"paragraph"_s);
    return blocks;
}

QString markup::line(const QString &text, qsizetype maximum)
{
    // Cut before as well: simplified() copies everything.
    const QString plain = text.left(4 * maximum).simplified();
    return plain.size() <= maximum ? plain : plain.left(maximum - 1) + u'\u2026';
}
