import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

// A glass card that drops from the panel. Its content decides the size.
OverlayWindow {
    id: root

    // Centre of the button that it belongs to, in window coordinates.
    property real anchorX: width
    // Wide popups line up with the end of the bar instead.
    property bool alignEnd: false
    // The control that gets the keyboard when the popup opens.
    property Item initialFocus
    property string accessibleName
    readonly property real maximumHeight: height - card.y - Theme.spaceMd
    default property alias cardContent: slot.data

    signal opening

    function openAt(buttonScreen: var, globalX: real): void {
        LayerShell.Window.wantsToBeOnActiveScreen = false;
        for (const candidate of Application.screens) {
            if (candidate.name === buttonScreen.name) {
                // Qt moves a window back to the screen that its geometry is on.
                x = candidate.virtualX;
                y = candidate.virtualY;
                width = candidate.width;
                height = candidate.height;
                screen = candidate;
            }
        }
        anchorX = globalX - buttonScreen.virtualX;
        start(Qt.PopupFocusReason);
    }

    function openOnActiveScreen(): void {
        LayerShell.Window.wantsToBeOnActiveScreen = true;
        // Opened by keyboard, so show where the focus is.
        start(Qt.ShortcutFocusReason);
    }

    function start(reason: int): void {
        opening();
        open = true;
        if (initialFocus)
            initialFocus.forceActiveFocus(reason);
    }

    // While it fades out, clicks already reach what is behind it.
    flags: Qt.FramelessWindowHint | (open ? 0 : Qt.WindowTransparentForInput)

    ShellSurface {
        id: card

        x: Math.round(Math.max(Theme.spaceSm, Math.min(root.alignEnd ? root.width : root.anchorX - width / 2, root.width - width - Theme.spaceSm)))
        y: Metrics.reserved + Theme.spaceXs
        width: slot.childrenRect.width
        height: slot.childrenRect.height
        opacity: root.progress
        scale: 0.96 + 0.04 * root.progress
        transformOrigin: Item.Top
        transform: Translate {
            y: -Theme.spaceSm * (1 - root.progress)
        }

        Accessible.role: Accessible.Dialog
        Accessible.name: root.accessibleName

        // Clicks on the card must not reach the background, which closes it.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        Item {
            id: slot

            anchors.fill: parent
        }
    }
}
