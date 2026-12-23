import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

Window {
    id: root

    readonly property ThemeSync themeSync: ThemeSync {}

    width: 600
    height: 48
    visible: true
    color: "transparent"

    LayerShell.Window.scope: "nexus-background"
    LayerShell.Window.anchors: LayerShell.Window.AnchorLeft
    LayerShell.Window.exclusionZone: height

    ShellSurface {
        anchors.fill: parent

        NexusLabel {
            anchors.centerIn: parent
            text: "Background"
        }
    }
}
