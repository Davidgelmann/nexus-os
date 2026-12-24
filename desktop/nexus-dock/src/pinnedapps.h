#pragma once

#include <QString>
#include <QStringList>

class QUrl;

/// Rules for the list of pinned applications. The list in the settings may name
/// applications that are not installed. The dock does not show those, but keeps
/// them, so they come back when the application does.
namespace nexus
{

/// "org.kde.dolphin" becomes "applications:org.kde.dolphin.desktop".
[[nodiscard]] QString launcherUrl(const QString &desktopId);
/// The reverse. Empty for programs without a desktop file.
[[nodiscard]] QString desktopId(const QUrl &launcherUrl);
[[nodiscard]] bool isInstalled(const QString &desktopId);

/// The list to save after the user changed what the dock shows.
///
/// `stored` is the list in the settings, `before` the part of it that was shown
/// and `after` the new order of the shown applications. Hidden applications stay
/// behind the application that they followed.
[[nodiscard]] QStringList mergePinnedApps(const QStringList &stored, const QStringList &before,
                                          const QStringList &after);

} // namespace nexus
