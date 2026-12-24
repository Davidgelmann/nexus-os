import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// A switch in quick settings that also says what its state is.
T.AbstractButton {
    id: root

    property string glyph
    property string detail
    property bool active: false
    // False for a tile that opens something instead of switching.
    property bool isSwitch: true

    implicitHeight: 56
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    padding: Theme.spaceSm

    Accessible.role: isSwitch ? Accessible.CheckBox : Accessible.Button
    Accessible.name: text
    Accessible.description: detail
    Accessible.checkable: isSwitch
    Accessible.checked: active
    Accessible.onPressAction: click()
    Accessible.onToggleAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.radiusLg - 2
        color: Qt.alpha(Theme.colors.textPrimary, root.down ? 0.14 : root.hovered ? 0.09 : 0.05)
        scale: root.down ? 0.98 : 1

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            radius: parent.radius + 3
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        Rectangle {
            id: circle

            anchors.verticalCenter: parent.verticalCenter
            width: 36
            height: 36
            radius: 18
            color: root.active ? Theme.colors.accent : Qt.alpha(Theme.colors.textPrimary, 0.09)

            Behavior on color {
                ColorAnimation {
                    duration: Theme.durationNormal
                }
            }

            Glyph {
                anchors.centerIn: parent
                name: root.glyph
                color: root.active ? Theme.colors.onAccent : Theme.colors.textPrimary
            }
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: circle.right
            anchors.leftMargin: Theme.spaceSm + 2
            anchors.right: parent.right

            NexusLabel {
                width: parent.width
                text: root.text
                font.pixelSize: Theme.fontBody - 1
                font.weight: Font.DemiBold
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                Accessible.ignored: true
            }

            NexusLabel {
                width: parent.width
                text: root.detail
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                Accessible.ignored: true
            }
        }
    }
}
