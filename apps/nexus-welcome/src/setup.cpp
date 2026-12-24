#include "setup.h"

#include "livesession.h"

#include <KService>

#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSetup, "nexus.welcome.setup")

Setup::Setup(QObject *parent)
    : QObject(parent)
    , m_settingsProgram(QStandardPaths::findExecutable(u"nexus-settings"_s))
    , m_liveSession(isLiveSession())
{
}

bool Setup::setShowAtLogin(bool show)
{
    const bool saved = m_firstRun.setShowAtLogin(show);
    Q_EMIT showAtLoginChanged();
    return saved;
}

bool Setup::setFinished()
{
    return m_firstRun.setFinished();
}

bool Setup::setColorMode(int mode)
{
    if (mode < int(AppearanceFile::ColorMode::System) || mode > int(AppearanceFile::ColorMode::Dark)) {
        qCWarning(lcSetup) << "Rejecting unknown colour mode" << mode;
        return false;
    }
    return m_appearance.setColorMode(static_cast<AppearanceFile::ColorMode>(mode));
}

bool Setup::setReducedMotion(bool reduced)
{
    return m_appearance.setReducedMotion(reduced);
}

bool Setup::setReducedTransparency(bool reduced)
{
    return m_appearance.setReducedTransparency(reduced);
}

bool Setup::installed(const QString &desktopId) const
{
    return bool(KService::serviceByStorageId(desktopId));
}

bool Setup::openNetworkSettings()
{
    if (m_settingsProgram.isEmpty() || !QProcess::startDetached(m_settingsProgram, {u"--page"_s, u"network"_s})) {
        qCWarning(lcSetup) << "Cannot start nexus-settings";
        return false;
    }
    return true;
}
