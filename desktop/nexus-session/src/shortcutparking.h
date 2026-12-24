#pragma once

#include <QString>

/// Hands global shortcuts over between Plasma and NEXUS.
///
/// KWin keeps every shortcut in the user's kglobalshortcutsrc and gives a key
/// to one owner only, even when that owner is not running. The Meta key would
/// stay with plasmashell in a NEXUS session, and with the NEXUS launcher in a
/// Plasma session. The shortcuts of the side that is not running are therefore
/// parked in another file. KWin must not run during these calls, because it
/// reads the file only when it starts.
class ShortcutParking
{
public:
    /// `shortcutsFile` is KWin's file. `parkingFile` holds the parked groups.
    ShortcutParking(QString shortcutsFile, QString parkingFile);

    /// Parks the shortcuts of plasmashell and brings back those of NEXUS.
    [[nodiscard]] bool enterNexus() const;
    /// The reverse. Running either twice changes nothing.
    [[nodiscard]] bool leaveNexus() const;

private:
    [[nodiscard]] bool exchange(bool toNexus) const;

    QString m_shortcutsFile;
    QString m_parkingFile;
};
