import QtQuick
import QtQuick.Templates as T

// Use as `T.ScrollBar.vertical: NexusScrollBar {}` in a Flickable or view.
T.ScrollBar {
    id: root

    implicitWidth: 10
    implicitHeight: 10
    padding: 2
    minimumSize: 0.08
    visible: size < 1 && policy !== T.ScrollBar.AlwaysOff

    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        radius: 3
        color: Theme.colors.controlBorder
        opacity: root.pressed ? 1 : root.active || root.hovered ? 0.8 : 0.35

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }
    }
}
