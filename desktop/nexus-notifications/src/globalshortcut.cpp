#include "globalshortcut.h"

#include <KGlobalAccel>

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcShortcut, "nexus.notifications.shortcut")

void GlobalShortcut::componentComplete()
{
    m_action.setObjectName(m_name);
    m_action.setText(m_text);
    m_action.setProperty("componentDisplayName", tr("NEXUS Notifications"));
    connect(&m_action, &QAction::triggered, this, &GlobalShortcut::activated);
    if (!KGlobalAccel::setGlobalShortcut(&m_action, QKeySequence(m_sequence))) {
        qCWarning(lcShortcut) << "Cannot register" << m_sequence << "for" << m_name;
    }
}
