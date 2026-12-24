import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

// The desktop background of one screen, below all other windows.
Window {
    id: root

    // Position of a right click in this window.
    signal menuRequested(real x, real y)
    signal pictureFailed

    visible: true
    color: Theme.colors.background
    flags: Qt.FramelessWindowHint
    title: qsTr("Desktop background")

    LayerShell.Window.scope: "nexus-background"
    LayerShell.Window.layer: LayerShell.Window.LayerBackground
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    // Also reaches below panels that reserve space.
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

    DesktopPicture {
        anchors.fill: parent
        source: ShellSettings.backgroundPicture
        onFailed: root.pictureFailed()
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        gesturePolicy: TapHandler.WithinBounds
        onTapped: eventPoint => root.menuRequested(eventPoint.position.x, eventPoint.position.y)
    }

    // The same for touch screens.
    TapHandler {
        acceptedDevices: PointerDevice.TouchScreen
        onLongPressed: root.menuRequested(point.position.x, point.position.y)
    }
}
