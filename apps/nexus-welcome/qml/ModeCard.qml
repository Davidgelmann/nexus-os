import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// One colour mode with a picture of it. The owner draws the ring around the
// chosen one, so that it can travel.
T.AbstractButton {
    id: root

    required property int mode
    property bool current: false
    readonly property int inset: Theme.spaceSm

    implicitWidth: 160
    implicitHeight: preview.height + label.implicitHeight + 3 * inset
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.weight: current ? Font.DemiBold : Font.Normal

    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: current
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    scale: pressed && !Theme.reducedMotion ? 0.97 : 1

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeSpring
        }
    }

    background: Rectangle {
        radius: Theme.radiusLg
        color: Qt.alpha(Theme.colors.surfaceHover, root.hovered && !root.current ? 0.7 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            shown: root.visualFocus
            anchors.margins: -4
            radius: parent.radius + 4
        }
    }

    contentItem: Item {
        DesktopPreview {
            id: preview

            x: root.inset
            y: root.inset
            width: root.width - 2 * root.inset
            height: Math.round(width * 0.625)
            mode: root.mode
        }

        Text {
            id: label

            anchors.horizontalCenter: parent.horizontalCenter
            y: preview.height + 2 * root.inset
            text: root.text
            font: root.font
            color: root.current ? Theme.colors.accent : Theme.colors.textPrimary
            textFormat: Text.PlainText
        }
    }
}
