import QtQuick
import QtQuick.Templates as T

// Push button with a text and an optional symbol. `Primary` is for the one main
// action of a view, `Danger` for actions that delete something.
T.Button {
    id: root

    enum Kind {
        Normal,
        Primary,
        Danger
    }

    property int kind: NexusButton.Kind.Normal
    property string symbol

    readonly property color contentColor: kind === NexusButton.Kind.Primary ? Theme.colors.onAccent : kind === NexusButton.Kind.Danger ? Theme.colors.onDanger : Theme.colors.textPrimary

    implicitWidth: row.implicitWidth + 2 * Theme.spaceMd
    implicitHeight: Theme.controlHeight
    focusPolicy: Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.weight: kind === NexusButton.Kind.Normal ? Font.Normal : Font.DemiBold
    opacity: enabled ? 1 : 0.45

    Accessible.name: text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    scale: root.pressed && !Theme.reducedMotion ? 0.97 : 1

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeSpring
        }
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: {
            switch (root.kind) {
            case NexusButton.Kind.Primary:
                return root.hovered ? Qt.alpha(Theme.colors.accent, 0.88) : Theme.colors.accent;
            case NexusButton.Kind.Danger:
                return root.hovered ? Qt.alpha(Theme.colors.danger, 0.88) : Theme.colors.danger;
            default:
                return Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 1 : 0.6);
            }
        }
        border.width: root.kind === NexusButton.Kind.Normal ? 1 : 0
        border.color: Theme.colors.controlBorder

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
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row

            anchors.centerIn: parent
            spacing: Theme.spaceSm

            NexusSymbol {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.symbol.length > 0
                name: root.symbol
                size: 18
                color: root.contentColor
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                font: root.font
                color: root.contentColor
                textFormat: Text.PlainText
            }
        }
    }
}
