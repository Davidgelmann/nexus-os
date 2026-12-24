import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Title of a column. A click sorts by it.
T.AbstractButton {
    id: root

    property bool current: false
    property bool descending: false
    property bool alignRight: false

    implicitHeight: 32
    implicitWidth: label.implicitWidth + 2 * Theme.spaceSm + 16
    focusPolicy: Qt.StrongFocus

    Accessible.name: current ? descending ? qsTr("%1, sorted, highest first").arg(text) : qsTr("%1, sorted, lowest first").arg(text) : qsTr("Sort by %1").arg(text)
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.radiusSm
        color: Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 0.8 : 0)

        FocusRing {
            radius: Theme.radiusSm
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        NexusLabel {
            id: label

            x: root.alignRight ? parent.width - width - Theme.spaceSm : Theme.spaceSm
            anchors.verticalCenter: parent.verticalCenter
            wrapMode: Text.NoWrap
            role: NexusLabel.Role.Secondary
            color: root.current ? Theme.colors.textPrimary : Theme.colors.textSecondary
            font.pixelSize: Theme.fontCaption
            font.weight: root.current ? Font.DemiBold : Font.Normal
            text: root.text
            Accessible.ignored: true
        }

        NexusSymbol {
            x: root.alignRight ? label.x - width - 2 : label.x + label.width + 2
            anchors.verticalCenter: parent.verticalCenter
            visible: root.current
            name: "go-down-symbolic"
            size: 14
            color: Theme.colors.textPrimary
            rotation: root.descending ? 0 : 180

            Behavior on rotation {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }
        }
    }
}
