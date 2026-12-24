#include "virtualdesktops.h"

#include <algorithm>

VirtualDesktops::VirtualDesktops(QObject *parent)
    : QObject(parent)
{
    using Info = TaskManager::VirtualDesktopInfo;
    connect(&m_info, &Info::currentDesktopChanged, this, &VirtualDesktops::changed);
    connect(&m_info, &Info::desktopIdsChanged, this, &VirtualDesktops::changed);
    connect(&m_info, &Info::numberOfDesktopsChanged, this, &VirtualDesktops::changed);
    connect(&m_info, &Info::desktopNamesChanged, this, &VirtualDesktops::changed);
}

void VirtualDesktops::activate(int index)
{
    const QVariantList ids = m_info.desktopIds();
    if (index >= 0 && index < ids.size() && index != current()) {
        m_info.requestActivate(ids.at(index));
    }
}

void VirtualDesktops::step(int steps)
{
    activate(target(current(), steps, count(), m_info.navigationWrappingAround()));
}

int VirtualDesktops::target(int current, int steps, int count, bool wrap)
{
    if (count <= 0 || current < 0) {
        return -1;
    }
    const int next = current + steps;
    return wrap ? ((next % count) + count) % count : std::clamp(next, 0, count - 1);
}
