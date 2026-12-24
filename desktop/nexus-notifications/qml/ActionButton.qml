import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Text button for the actions of a notification.
T.AbstractButton {
    id: root

    property bool primary: false

    implicitWidth: Math.max(64, label.implicitWidth + 2 * Theme.spaceMd)
    implicitHeight: 32
    focusPolicy: Qt.TabFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.weight: Font.Medium
    opacity: enabled ? 1 : 0.5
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

    background: Item {
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusMd
            color: root.primary ? Theme.colors.accent : Theme.colors.textPrimary
            opacity: root.primary ? (root.pressed ? 0.8 : root.hovered ? 0.9 : 1) : (root.pressed ? 0.18 : root.hovered ? 0.13 : 0.07)

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationFast
                }
            }
        }
    }

    contentItem: Text {
        id: label

        text: root.text
        font: root.font
        color: root.primary ? Theme.colors.onAccent : Theme.colors.textPrimary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    FocusRing {
        shown: root.visualFocus
    }
}
