import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// A button that is only text until the mouse or the keyboard reaches it.
T.AbstractButton {
    id: root

    implicitWidth: label.implicitWidth + 2 * 12
    implicitHeight: 36
    focusPolicy: Qt.TabFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.weight: Font.Medium
    scale: pressed ? 0.96 : 1

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationFast
            easing.type: Easing.OutCubic
        }
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.hovered || root.visualFocus ? Theme.colors.surfaceHover : "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.colors.focus

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
    }

    contentItem: NexusLabel {
        id: label

        text: root.text
        font: root.font
        color: root.hovered || root.visualFocus ? Theme.colors.textPrimary : Theme.colors.textSecondary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.NoWrap
        Accessible.ignored: true
    }
}
