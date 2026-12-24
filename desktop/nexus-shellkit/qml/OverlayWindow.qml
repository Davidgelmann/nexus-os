import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI

// Full screen, transparent window for popups such as the launcher or quick
// settings. It takes the keyboard while it is open. Escape and a click beside
// the content close it. Place the content as children and bind its opacity and
// position to `progress`, which runs from 0 to 1 and back.
Window {
    id: root

    property bool open: false
    property real progress: open ? 1 : 0
    // Name for KWin and for tests.
    property string scope: "nexus-overlay"
    default property alias content: body.data

    signal dismissed

    function dismiss(): void {
        open = false;
        dismissed();
    }

    visible: open || progress > 0
    color: "transparent"
    flags: Qt.FramelessWindowHint

    // The compositor closes the window when its screen goes away.
    onClosing: open = false

    LayerShell.Window.scope: root.scope
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: root.open ? LayerShell.Window.KeyboardInteractivityExclusive : LayerShell.Window.KeyboardInteractivityNone

    Behavior on progress {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }

    // While it closes, clicks already belong to the windows below: an empty
    // region that limits input leaves nothing for this window.
    SurfaceRegion {
        blur: false
        input: !root.open
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        enabled: root.open
        onClicked: root.dismiss()
    }

    FocusScope {
        id: body

        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: root.dismiss()
    }
}
