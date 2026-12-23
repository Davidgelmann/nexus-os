import QtQuick
import QtQuick.Templates as T

T.AbstractButton {
    id: root

    property bool current: false

    implicitWidth: label.implicitWidth + 2 * Theme.spaceMd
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

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.current ? Theme.colors.accentSubtle : root.hovered ? Theme.colors.surfaceHover : "transparent"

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
        id: label

        leftPadding: Theme.spaceMd
        rightPadding: Theme.spaceMd
        text: root.text
        font: root.font
        color: root.current ? Theme.colors.accent : Theme.colors.textPrimary
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }
}
