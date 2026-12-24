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

using Matches = bool (*)(const QString &);

void copyGroups(const KConfig &from, KConfig &to, Matches matches)
{
    const QStringList groups = from.groupList();
    for (const QString &name : groups) {
        if (matches(name)) {
            // What `from` has is the one to use, so nothing old may remain.
            to.deleteGroup(name);
            KConfigGroup target = to.group(name);
            from.group(name).copyTo(&target);
        }
    }
}

void deleteGroups(KConfig &config, Matches matches)
{
    const QStringList groups = config.groupList();
    for (const QString &name : groups) {
        if (matches(name)) {
            config.deleteGroup(name);
        }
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
    const Matches leaving = toNexus ? isPlasma : isNexus;
    const Matches arriving = toNexus ? isNexus : isPlasma;
    // A group is deleted only after its copy in the other file was saved. When
    // this is interrupted or the disk is full, every group is therefore still
    // in one of the files, and the next call finishes the work.
    copyGroups(shortcuts, parking, leaving);
    if (!shortcuts.isConfigWritable(false) || !parking.sync()) {
        qCWarning(lcShortcuts) << "Cannot save" << m_shortcutsFile << "or" << m_parkingFile;
        return false;
    }
    copyGroups(parking, shortcuts, arriving);
    deleteGroups(shortcuts, leaving);
    if (!shortcuts.sync()) {
        qCWarning(lcShortcuts) << "Cannot save" << m_shortcutsFile;
        return false;
    }
    deleteGroups(parking, arriving);
    if (!parking.sync()) {
        qCWarning(lcShortcuts) << "Cannot save" << m_parkingFile;
        return false;
    }
    return true;
}
