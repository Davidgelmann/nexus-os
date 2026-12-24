#include "shortcutparking.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>

#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcShortcuts, "nexus.session.shortcuts")

namespace
{

/// Group names are the names of the programs that own the shortcuts.
bool isPlasma(const QString &group)
{
    return group == "plasmashell"_L1;
}

bool isNexus(const QString &group)
{
    return group.startsWith("nexus-"_L1);
}

void moveGroups(KConfig &from, KConfig &to, bool (*matches)(const QString &))
{
    const QStringList groups = from.groupList();
    for (const QString &name : groups) {
        if (!matches(name)) {
            continue;
        }
        // What is in use now is newer than an old copy.
        to.deleteGroup(name);
        KConfigGroup target = to.group(name);
        from.group(name).copyTo(&target);
        from.deleteGroup(name);
    }
}

} // namespace

ShortcutParking::ShortcutParking(QString shortcutsFile, QString parkingFile)
    : m_shortcutsFile(std::move(shortcutsFile))
    , m_parkingFile(std::move(parkingFile))
{
}

bool ShortcutParking::enterNexus() const
{
    return exchange(true);
}

bool ShortcutParking::leaveNexus() const
{
    return exchange(false);
}

bool ShortcutParking::exchange(bool toNexus) const
{
    if (!QDir().mkpath(QFileInfo(m_parkingFile).path())) {
        qCWarning(lcShortcuts) << "Cannot create the folder of" << m_parkingFile;
        return false;
    }
    KConfig shortcuts(m_shortcutsFile, KConfig::SimpleConfig);
    KConfig parking(m_parkingFile, KConfig::SimpleConfig);
    moveGroups(shortcuts, parking, toNexus ? isPlasma : isNexus);
    moveGroups(parking, shortcuts, toNexus ? isNexus : isPlasma);
    // The shortcuts that leave are saved in the other file by now, so they
    // cannot get lost when the second write fails.
    if (!shortcuts.isConfigWritable(false) || !parking.sync() || !shortcuts.sync()) {
        qCWarning(lcShortcuts) << "Cannot save" << m_shortcutsFile << "or" << m_parkingFile;
        return false;
    }
    return true;
}
