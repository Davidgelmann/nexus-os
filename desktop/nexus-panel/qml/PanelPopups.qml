import QtQuick

// The popups of all panels. One is open at a time, on the screen of the panel
// that was clicked.
QtObject {
    id: root

    readonly property QuickSettings quickSettings: QuickSettings {}
    readonly property CalendarPopup calendar: CalendarPopup {}
    readonly property MenuPopup windowMenu: MenuPopup {
        scope: "nexus-panel-window-menu"
        title: ActiveWindow.title
        entries: [
            {
                id: 1,
                label: qsTr("Minimise"),
                enabled: ActiveWindow.canMinimize,
                glyph: "minimize"
            },
            {
                id: 2,
                label: ActiveWindow.maximized ? qsTr("Restore") : qsTr("Maximise"),
                enabled: ActiveWindow.canMaximize,
                glyph: ActiveWindow.maximized ? "restore" : "maximize"
            },
            {
                separator: true
            },
            {
                id: 3,
                label: qsTr("Close"),
                enabled: ActiveWindow.canClose,
                glyph: "close"
            }
        ]
        onTriggered: id => {
            if (id === 1)
                ActiveWindow.minimize();
            else if (id === 2)
                ActiveWindow.toggleMaximized();
            else
                ActiveWindow.close();
        }
    }
    readonly property MenuPopup trayMenu: MenuPopup {
        scope: "nexus-panel-tray-menu"
        entries: root.trayMenuSource.items
        loading: root.trayMenuSource.loading
        onTriggered: id => root.trayMenuSource.trigger(id)
        onSubmenuOpened: id => root.trayMenuSource.openSubmenu(id)
        onOpenChanged: {
            if (!open)
                root.trayMenuSource.close();
        }
    }
    readonly property DBusMenu trayMenuSource: DBusMenu {
        onFailed: root.trayMenu.open = false
    }

    readonly property list<PanelPopup> all: [quickSettings, calendar, windowMenu, trayMenu]

    readonly property string openName: quickSettings.open ? "quick-settings" : calendar.open ? "calendar" : windowMenu.open ? "window-menu" : trayMenu.open ? "tray-menu" : ""

    function closeAll(): void {
        for (const popup of all)
            popup.open = false;
    }

    // Opens a popup below `button`, or closes it.
    function toggleBelow(popup: PanelPopup, button: Item): void {
        if (popup.open)
            popup.open = false;
        else
            openBelow(popup, button);
    }

    function openBelow(popup: PanelPopup, button: Item): void {
        closeAll();
        popup.openAt(button.Screen, button.mapToGlobal(button.width / 2, 0).x);
    }

    function openTrayMenu(item: StatusNotifierItem, button: Item): void {
        trayMenu.title = item.title;
        openBelow(trayMenu, button);
        trayMenuSource.open(item.menuService, item.menuPath);
    }

    // Views for other components and for shortcuts.
    function popupOf(view: string): PanelPopup {
        return view === "calendar" ? calendar : quickSettings;
    }

    function toggleView(view: string): void {
        if (popupOf(view).open)
            closeAll();
        else
            showView(view);
    }

    function showView(view: string): void {
        const popup = popupOf(view);
        if (popup.open)
            return;
        closeAll();
        popup.openOnActiveScreen();
    }
}
