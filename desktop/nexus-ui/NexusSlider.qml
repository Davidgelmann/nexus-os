import QtQuick
import QtQuick.Templates as T

// Horizontal slider. Give it an `accessibleName`, because it shows no text.
T.Slider {
    id: root

    property string accessibleName

    implicitWidth: 200
    implicitHeight: Theme.controlHeight
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45

    Accessible.name: accessibleName

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + (root.availableHeight - height) / 2
        width: root.availableWidth
        height: 6
        radius: 3
        color: Theme.colors.surfaceHover
        border.width: 1
        border.color: Theme.colors.controlBorder

        Rectangle {
            width: Math.max(parent.height, root.visualPosition * (parent.width - root.handle.width) + root.handle.width / 2)
            height: parent.height
            radius: parent.radius
            color: Theme.colors.accent
        }
    }

    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + (root.availableHeight - height) / 2
        width: 20
        height: 20
        radius: 10
        color: Theme.colors.accent
        border.width: 3
        border.color: Theme.colors.surface
        scale: root.pressed && !Theme.reducedMotion ? 1.2 : 1

        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeSpring
            }
        }

        FocusRing {
            shown: root.visualFocus
            radius: 13
        }
    }
}
