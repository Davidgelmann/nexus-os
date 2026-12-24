import QtQuick
import QtQuick.Templates as T

// Square button that shows only a symbol. `text` is its name for screen readers
// and its tooltip, so it is always needed.
T.Button {
    id: root

    required property string symbol
    property int symbolSize: 18

    implicitWidth: Theme.controlHeight
    implicitHeight: Theme.controlHeight
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.4

    Accessible.name: text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    scale: root.pressed && !Theme.reducedMotion ? 0.94 : 1

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeSpring
        }
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.checked ? Theme.colors.accentSubtle : Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 0.8 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        NexusSymbol {
            anchors.centerIn: parent
            name: root.symbol
            size: root.symbolSize
            color: root.checked ? Theme.colors.accent : Theme.colors.textPrimary
        }
    }

    T.ToolTip {
        id: tip

        x: (root.width - width) / 2
        y: root.height + Theme.spaceXs
        implicitWidth: contentItem.implicitWidth + 2 * Theme.spaceSm
        implicitHeight: contentItem.implicitHeight + 2 * Theme.spaceXs
        padding: Theme.spaceXs
        leftPadding: Theme.spaceSm
        rightPadding: Theme.spaceSm
        margins: Theme.spaceXs
        delay: 600
        visible: root.hovered && !root.pressed && root.text.length > 0
        text: root.text

        contentItem: Text {
            text: tip.text
            color: Theme.colors.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            textFormat: Text.PlainText
        }

        background: Rectangle {
            radius: Theme.radiusSm
            color: Theme.colors.surface
            border.width: 1
            border.color: Theme.colors.border
        }
    }
}
