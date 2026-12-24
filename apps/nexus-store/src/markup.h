#pragma once

#include <QString>
#include <QVariantList>

/// Text of a catalogue is written by strangers, so it is never handed to a
/// widget that understands links, pictures or styles.
namespace markup
{

/// Splits an AppStream description into { kind, text } objects, where kind is
/// "paragraph", "bullet" or the number of a numbered item, such as "2.".
/// All text is plain. Anything that is not a paragraph or a list is dropped
/// and only its text stays.
[[nodiscard]] QVariantList blocks(const QString &description);

/// A name or another short text on one line. Longer ones are cut, so a hostile
/// catalogue cannot fill the window or the memory.
[[nodiscard]] QString line(const QString &text, qsizetype maximum = 200);

} // namespace markup
