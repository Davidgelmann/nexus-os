pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import Nexus.ShellKit

QtObject {
    id: root

    readonly property ThemeSync themeSync: ThemeSync {}
    readonly property PanelPopups popups: PanelPopups {}

    readonly property Instantiator panels: Instantiator {
        model: Application.screens

        PanelWindow {
            required property var modelData

            screen: modelData
            // Qt moves a window back to the screen that its position is on.
            x: modelData.virtualX
            y: modelData.virtualY
            popups: root.popups
        }
    }

    // For other components and for tests.
    readonly property Binding status: Binding {
        target: ComponentService
        property: "status"
        value: ({
                "activeWindow": ActiveWindow.name,
                "currentDesktop": VirtualDesktops.current,
                "inSnapshot": SystemState.inSnapshot,
                "trayItems": TrayModel.count,
                "popup": root.popups.openName
            })
    }

    // The panel never has the keyboard, so these keys and the D-Bus views are
    // the way to its popups without a mouse.
    readonly property GlobalShortcut settingsShortcut: GlobalShortcut {
        name: "nexus-quick-settings"
        description: qsTr("Open quick settings")
        keys: "Meta+A"
        onTriggered: root.popups.toggleView("quick-settings")
    }
    readonly property GlobalShortcut calendarShortcut: GlobalShortcut {
        name: "nexus-calendar"
        description: qsTr("Open the calendar")
        keys: "Meta+C"
        onTriggered: root.popups.toggleView("calendar")
    }
    readonly property Connections requests: Connections {
        target: ComponentService

        function onToggleRequested(view: string): void {
            root.popups.toggleView(view);
        }
        function onShowRequested(view: string): void {
            root.popups.showView(view);
        }
        function onHideRequested(): void {
            root.popups.closeAll();
        }
    }
}
