import QtQuick
import Nexus.UI
import Nexus.ShellKit

OverlayWindow {
    id: root

    readonly property ThemeSync themeSync: ThemeSync {}

    scope: "nexus-notifications"

    Connections {
        target: ComponentService

        function onToggleRequested(view: string): void {
            root.open = !root.open;
        }
    }

    ShellSurface {
        anchors.centerIn: parent
        width: 480
        height: 320
        opacity: root.progress

        NexusLabel {
            anchors.centerIn: parent
            text: "Notifications"
        }
    }
}
