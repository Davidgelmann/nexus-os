import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// One program. The list has the keyboard focus, not its rows.
T.AbstractButton {
    id: root

    required property int index
    required property int pid
    required property string name
    required property string user
    required property bool own
    required property real processor
    required property real memory

    property bool current: false
    property bool showUser: true
    property int userWidth: 0
    property int numberWidth: 0

    implicitHeight: 40
    focusPolicy: Qt.NoFocus

    Accessible.role: Accessible.ListItem
    Accessible.name: qsTr("%1, processor %2, memory %3").arg(name).arg(Format.finePercent(processor)).arg(Format.memory(memory))
    Accessible.selected: current
    Accessible.onPressAction: click()

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.current ? Theme.colors.accentSubtle : Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 0.7 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
    }

    contentItem: RowLayout {
        spacing: 0

        NexusLabel {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spaceSm
            Layout.rightMargin: Theme.spaceSm
            elide: Text.ElideRight
            wrapMode: Text.NoWrap
            text: root.name
        }

        NexusLabel {
            Layout.preferredWidth: root.userWidth
            Layout.leftMargin: Theme.spaceSm
            Layout.rightMargin: -Theme.spaceSm
            visible: root.showUser
            role: NexusLabel.Role.Secondary
            elide: Text.ElideRight
            wrapMode: Text.NoWrap
            text: root.user
        }

        NexusLabel {
            Layout.preferredWidth: root.numberWidth - Theme.spaceSm
            Layout.rightMargin: Theme.spaceSm
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.NoWrap
            font.features: {
                "tnum": 1
            }
            color: root.processor < 0.0005 ? Theme.colors.textSecondary : Theme.colors.textPrimary
            text: Format.finePercent(root.processor)
        }

        NexusLabel {
            Layout.preferredWidth: root.numberWidth - Theme.spaceSm
            Layout.rightMargin: Theme.spaceSm
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.NoWrap
            font.features: {
                "tnum": 1
            }
            text: Format.memory(root.memory)
        }
    }
}
