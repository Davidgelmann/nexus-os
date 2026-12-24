#include "dockmenu.h"

#include <KService>
#include <KServiceAction>

#include <QCoreApplication>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

enum Section {
    Windows,
    Actions,
    Pinning,
    Management,
    Closing
};

struct Text {
    Q_DECLARE_TR_FUNCTIONS(DockMenu)
};

/// Returns true if one of the actions already opens a new window.
bool addApplicationActions(QList<DockMenuEntry> &menu, const QString &desktopId)
{
    const KService::Ptr service = desktopId.isEmpty() ? KService::Ptr() : KService::serviceByStorageId(desktopId);
    if (!service) {
        return false;
    }
    bool opensWindow = false;
    const QList<KServiceAction> actions = service->actions();
    for (const KServiceAction &action : actions) {
        if (action.noDisplay() || action.isSeparator() || action.text().isEmpty()) {
            continue;
        }
        const QString name = action.name().toLower().remove(u'-').remove(u'_');
        opensWindow = opensWindow || name == "newwindow"_L1;
        menu.append({.action = u"application"_s,
                     .argument = action.name(),
                     .text = action.text(),
                     .icon = action.icon(),
                     .section = Actions});
    }
    return opensWindow;
}

void addDesktops(QList<DockMenuEntry> &menu, const nexus::MenuRequest &request)
{
    const auto &windows = request.windows;
    const bool changeable = std::all_of(windows.cbegin(), windows.cend(),
                                        [](const nexus::MenuWindow &window) { return window.desktopsChangeable; });
    if (request.desktops.size() < 2 || !changeable) {
        return;
    }
    const QString parent = u"desktops"_s;
    menu.append({.action = parent,
                 .text = Text::tr("Move to desktop"),
                 .icon = u"virtual-desktops"_s,
                 .section = Management,
                 .expandable = true});
    const auto add = [&menu, &parent](const QString &id, const QString &name, bool checked) {
        menu.append({.action = u"desktop"_s,
                     .argument = id,
                     .text = name,
                     .section = Management,
                     .checkable = true,
                     .checked = checked,
                     .parentAction = parent});
    };
    const bool everywhere = std::all_of(windows.cbegin(), windows.cend(),
                                        [](const nexus::MenuWindow &window) { return window.onAllDesktops; });
    add({}, Text::tr("All desktops"), everywhere);
    for (const nexus::MenuDesktop &desktop : request.desktops) {
        const bool here =
            !everywhere && std::all_of(windows.cbegin(), windows.cend(), [&desktop](const nexus::MenuWindow &window) {
                return window.desktops.contains(desktop.id);
            });
        add(desktop.id, desktop.name, here);
    }
}

} // namespace

QList<DockMenuEntry> nexus::buildMenu(const MenuRequest &request)
{
    QList<DockMenuEntry> menu;
    const auto &windows = request.windows;
    for (const MenuWindow &window : windows) {
        menu.append({.action = u"window"_s,
                     .argument = window.id,
                     .text = window.title.isEmpty() ? Text::tr("Untitled window") : window.title.simplified(),
                     .section = Windows,
                     .checkable = true,
                     .checked = window.active});
    }

    const bool opensWindow = addApplicationActions(menu, request.desktopId);
    if (request.canLaunch && !(opensWindow && !windows.isEmpty())) {
        menu.append({.action = u"new"_s,
                     .text = windows.isEmpty() ? Text::tr("Open") : Text::tr("New window"),
                     .icon = windows.isEmpty() ? u"system-run"_s : u"window-new"_s,
                     .section = Actions});
    }
    if (!request.desktopId.isEmpty()) {
        menu.append({.action = u"pin"_s,
                     .text = request.pinned ? Text::tr("Remove from dock") : Text::tr("Keep in dock"),
                     .icon = request.pinned ? u"window-unpin"_s : u"window-pin"_s,
                     .section = Pinning});
    }
    if (windows.isEmpty()) {
        return menu;
    }

    const bool several = windows.size() > 1;
    const bool allMinimized =
        std::all_of(windows.cbegin(), windows.cend(), [](const MenuWindow &window) { return window.minimized; });
    if (allMinimized) {
        menu.append({.action = u"restore"_s,
                     .text = several ? Text::tr("Restore all") : Text::tr("Restore"),
                     .icon = u"window-restore"_s,
                     .section = Management});
    } else {
        menu.append({.action = u"minimize"_s,
                     .text = several ? Text::tr("Minimise all") : Text::tr("Minimise"),
                     .icon = u"window-minimize"_s,
                     .section = Management});
    }
    if (!several && windows.first().maximizable) {
        const bool maximized = windows.first().maximized;
        menu.append({.action = u"maximize"_s,
                     .text = maximized ? Text::tr("Restore size") : Text::tr("Maximise"),
                     .icon = maximized ? u"window-restore"_s : u"window-maximize"_s,
                     .section = Management});
    }
    addDesktops(menu, request);
    menu.append({.action = u"close"_s,
                 .text = several ? Text::tr("Close all %n windows", nullptr, int(windows.size())) : Text::tr("Close"),
                 .icon = u"window-close"_s,
                 .section = Closing});
    return menu;
}
