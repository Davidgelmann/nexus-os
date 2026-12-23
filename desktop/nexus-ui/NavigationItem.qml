import QtQuick
import QtQuick.Templates as T

// Entry of a NavigationBar, which draws the marker behind the current one.
T.AbstractButton {
    id: root

    property bool current: false
    // Optional symbol before the text.
    property string symbol

    implicitWidth: Math.ceil(metrics.advanceWidth) + 2 * Theme.spaceMd + (symbol.length > 0 ? 28 : 0)
    implicitHeight: Theme.controlHeight
    focusPolicy: Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.weight: current ? Font.DemiBold : Font.Normal

    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.selected: current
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

    // Selected text is heavier. Reserving that width keeps the layout still.
    TextMetrics {
        id: metrics

        font.family: root.font.family
        font.pixelSize: root.font.pixelSize
        font.weight: Font.DemiBold
        text: root.text
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: Qt.alpha(Theme.colors.surfaceHover, root.hovered && !root.current ? 0.7 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            shown: root.visualFocus
        }
    }

    contentItem: Text {
        leftPadding: Theme.spaceMd + (root.symbol.length > 0 ? 28 : 0)
        rightPadding: Theme.spaceMd
        text: root.text
        font: root.font
        color: root.current ? Theme.colors.accent : Theme.colors.textPrimary
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationNormal
            }
        }

        NexusSymbol {
            x: Theme.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            visible: root.symbol.length > 0
            name: root.symbol
            size: 18
            color: root.current ? Theme.colors.accent : Theme.colors.textPrimary
        }
    }
}
