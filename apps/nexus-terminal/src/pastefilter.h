#pragma once

#include <QString>

namespace terminal
{

/// Text from the clipboard as a keyboard would send it: line ends become
/// Return, and control characters other than Tab are removed, so pasted text
/// cannot press keys or end a bracketed paste.
[[nodiscard]] QString cleanPaste(const QString &text);

/// Pasting this text could run a command without the user pressing Return.
[[nodiscard]] bool hasLineBreak(const QString &text);

/// A window title from a program, on one line and without invisible characters.
[[nodiscard]] QString cleanTitle(const QString &text);

} // namespace terminal
