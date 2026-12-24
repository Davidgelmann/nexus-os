#include "dockshortcuts.h"

#include <KGlobalAccel>

#include <QAction>
#include <QKeySequence>

using namespace Qt::StringLiterals;

DockShortcuts::DockShortcuts(QObject *parent)
    : QObject(parent)
{
    for (int slot = 0; slot < Count; ++slot) {
        auto *action = new QAction(tr("Activate dock entry %1").arg(slot + 1), this);
        action->setObjectName(u"activate-dock-entry-%1"_s.arg(slot + 1));
        action->setProperty("componentDisplayName", tr("NEXUS Dock"));
        connect(action, &QAction::triggered, this, [this, slot] { Q_EMIT activated(slot); });
        KGlobalAccel::setGlobalShortcut(action, QKeySequence(Qt::META | Qt::Key(Qt::Key_1 + slot)));
    }
}
