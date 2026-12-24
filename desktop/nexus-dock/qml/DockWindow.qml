import QtQuick
import org.kde.layershell as LayerShell
import Nexus.ShellKit

// The transparent window that holds the dock of one screen, and its menu. It
// spans the whole width and keeps its size, so nothing jumps while icons grow.
// Clicks outside the glass go to the window below.
Window {
    id: root

    required property DockModel dockModel
    required property RemoteComponent launcher
    // One of Application.screens.
    required property var output

    function peek(): void {
        bar.peek();
    }

    // Qt puts a new window on the screen that contains its position.
    screen: output
    x: output.virtualX
    y: output.virtualY
    width: output.width
    height: bar.implicitHeight
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus
    title: qsTr("Dock")

    LayerShell.Window.scope: "nexus-dock"
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    LayerShell.Window.exclusionZone: ShellSettings.dockAutoHide ? 0 : bar.reservedHeight

    DockBar {
        id: bar

        anchors.fill: parent
        dockModel: root.dockModel
        preferredIconSize: ShellSettings.dockIconSize
        autoHide: ShellSettings.dockAutoHide
        launcherAvailable: root.launcher.available
        menuOpen: menu.open
        onLauncherRequested: root.launcher.toggle("")
        onMenuRequested: (key, center) => menu.openFor(key, center, root.height - bar.restingTop)
    }

    DockMenu {
        id: menu

        output: root.output
        dockModel: root.dockModel
    }
}
