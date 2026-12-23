#pragma once

#include <QDateTime>
#include <QString>

namespace nexus
{

enum class LinkPolicy {
    WebOnly,
    /// Also links to local files. Only for text that KDE's job tracker wrote.
    WebAndFiles
};

/// Turns text from an application into markup that is safe for Text.StyledText.
/// Only bold, italic, underlined text, line breaks and links with a known
/// scheme stay. Images never stay: the description takes their place, so
/// nothing is loaded. Text that is not valid markup is shown as it is.
[[nodiscard]] QString safeMarkup(const QString &text, LinkPolicy links = LinkPolicy::WebOnly);

/// True for a link that may be opened when the user clicks it.
[[nodiscard]] bool isSafeLink(const QString &link, LinkPolicy links = LinkPolicy::WebOnly);

/// The name of an icon, or the path of a small regular file. Anything else,
/// for example a device file, gives an empty text.
[[nodiscard]] QString safeIconName(const QString &name);

/// "now", "5 min", "14:30", "Mon 14:30" or a date, relative to `now`.
[[nodiscard]] QString timeText(const QDateTime &time, const QDateTime &now);

} // namespace nexus
