#include "globalshortcut.h"

#include <KGlobalAccel>

GlobalShortcut::GlobalShortcut(QObject *parent)
    : QObject(parent)
{
    connect(&m_action, &QAction::triggered, this, &GlobalShortcut::triggered);
}

void GlobalShortcut::componentComplete()
{
    m_action.setObjectName(m_name);
    m_action.setText(m_description);
    KGlobalAccel::setGlobalShortcut(&m_action, QKeySequence::fromString(m_keys, QKeySequence::PortableText));
}
