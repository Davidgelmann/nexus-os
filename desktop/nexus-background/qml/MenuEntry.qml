import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// One line of the desktop menu.
T.AbstractButton {
    id: root

    implicitWidth: label.implicitWidth + leftPadding + rightPadding
    implicitHeight: Theme.controlHeight
    leftPadding: Theme.spaceMd
    rightPadding: Theme.spaceMd
    focusPolicy: Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody

    Accessible.role: Accessible.MenuItem
    Accessible.name: text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.down ? Theme.colors.accentSubtle : Theme.colors.surfaceHover
        opacity: root.hovered || root.down ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }

    contentItem: Text {
        id: label

        text: root.text
        font: root.font
        color: Theme.colors.textPrimary
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    FocusRing {
        anchors.margins: 0
        radius: Theme.radiusMd
        shown: root.visualFocus
    }
}
