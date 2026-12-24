#pragma once

#include <QString>

/// Names of applications as AppStream uses them, for example "org.kde.kate".
namespace applicationid
{

/// True for text that can be an AppStream component ID.
[[nodiscard]] bool isValid(const QString &id);

/// The same application in two catalogues. Older catalogue data has ".desktop"
/// at the end of the ID and newer data does not.
[[nodiscard]] QString key(const QString &componentId);

/// ID in "appstream://ID" or a plain ID from the command line. Empty when the
/// text is something else.
[[nodiscard]] QString fromRequest(const QString &text);

} // namespace applicationid
