#include "launchershortcut.h"

#include <KGlobalAccel>

#include <QDBusConnection>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcShortcut, "nexus.launcher.shortcut")

LauncherShortcut::LauncherShortcut(QObject *parent)
    : QObject(parent)
{
    connect(&m_action, &QAction::triggered, this, &LauncherShortcut::activated);
    if (!QDBusConnection::sessionBus().isConnected()) {
        qCWarning(lcShortcut) << "No session bus, so there is no global shortcut";
        return;
    }
    // KGlobalAccel stores the user's choice under these names. Do not rename.
    m_action.setObjectName(u"toggle"_s);
    m_action.setText(tr("Open the launcher"));
    m_action.setProperty("componentName", u"nexus-launcher"_s);
    m_action.setProperty("componentDisplayName", tr("NEXUS Launcher"));
    const QList<QKeySequence> keys{QKeySequence(Qt::Key_Meta), QKeySequence(Qt::META | Qt::Key_Space)};
    if (!KGlobalAccel::setGlobalShortcut(&m_action, keys)) {
        qCWarning(lcShortcut) << "The global shortcut could not be registered";
    }
}
