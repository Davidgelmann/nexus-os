import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// A button in the bar. It fills the height up to the screen edge, but draws
// its highlight only inside the bar.
T.AbstractButton {
    id: root

    property string tooltip: text
    // Its popup is open.
    property bool opened: false

    signal scrolled(int steps)

    height: Metrics.gap + Metrics.barHeight
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    leftPadding: Theme.spaceSm + 2
    rightPadding: Theme.spaceSm + 2
    topPadding: Metrics.gap
    topInset: Metrics.gap + Theme.spaceXs
    bottomInset: Theme.spaceXs
    // The panel never has the keyboard.
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: click()

    onHoveredChanged: hovered ? Metrics.hover(root, root.tooltip) : Metrics.unhover(root)
    onTooltipChanged: {
        if (Metrics.hovered === root)
            Metrics.hoveredText = tooltip;
    }
    onPressed: Metrics.unhover(root)
    Component.onDestruction: Metrics.unhover(root)

    WheelHandler {
        property real pending: 0

        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            pending += event.angleDelta.y + event.angleDelta.x;
            // One notch of a mouse wheel is 120. Touchpads send less at a time.
            const steps = Math.trunc(pending / 120);
            if (steps !== 0) {
                pending -= steps * 120;
                root.scrolled(steps);
            }
        }
    }

    background: Rectangle {
        radius: height / 2
        color: Qt.alpha(Theme.colors.textPrimary, root.down ? 0.16 : root.opened ? 0.12 : root.hovered ? 0.08 : 0)
        scale: root.down ? 0.96 : 1

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationFast
                easing.type: Easing.OutCubic
            }
        }
    }
}
