import QtQuick
import QtQuick.Templates as T
import Nexus.UI

T.AbstractButton {
    id: root

    property bool primary: false

    implicitWidth: implicitContentWidth + 2 * Theme.spaceMd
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
        color: root.primary ? Theme.colors.accent : Qt.alpha(Theme.colors.textPrimary, root.hovered ? 0.13 : 0.07)
        opacity: root.primary && root.hovered ? 0.9 : 1
        scale: root.down ? 0.96 : 1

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

    contentItem: NexusLabel {
        text: root.text
        color: root.primary ? Theme.colors.onAccent : Theme.colors.textPrimary
        font.pixelSize: Theme.fontBody - 1
        font.weight: Font.DemiBold
        wrapMode: Text.NoWrap
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        Accessible.ignored: true
    }
}
