import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// A round button with a glyph, for popups.
T.AbstractButton {
    id: root

    property string glyph
    property bool active: false
    property int glyphSize: Metrics.glyphSize

    implicitWidth: 36
    implicitHeight: 36
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: height / 2
        color: root.active ? Theme.colors.accent : Qt.alpha(Theme.colors.textPrimary, root.down ? 0.18 : root.hovered ? 0.13 : 0.07)
        scale: root.down ? 0.94 : 1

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
            radius: height / 2
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        Glyph {
            anchors.centerIn: parent
            name: root.glyph
            size: root.glyphSize
            color: root.active ? Theme.colors.onAccent : Theme.colors.textPrimary
        }
    }
}
