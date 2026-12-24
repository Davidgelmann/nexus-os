import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Small round button with a symbol only. `text` is its accessible name.
T.AbstractButton {
    id: root

    required property string glyph
    property real glyphRotation: 0

    implicitWidth: 28
    implicitHeight: 28
    focusPolicy: Qt.TabFocus
    scale: pressed ? 0.9 : 1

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
        radius: height / 2
        color: Theme.colors.textPrimary
        opacity: root.pressed ? 0.16 : root.hovered ? 0.1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }

    contentItem: Item {
        Glyph {
            anchors.centerIn: parent
            name: root.glyph
            size: 18
            color: root.hovered || root.visualFocus ? Theme.colors.textPrimary : Theme.colors.textSecondary
            rotation: root.glyphRotation

            Behavior on rotation {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    FocusRing {
        shown: root.visualFocus
        radius: height / 2
    }
}
