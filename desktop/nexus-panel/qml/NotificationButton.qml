import QtQuick
import Nexus.UI
import Nexus.ShellKit

// Opens the notification history. Hidden while no component provides it.
PanelButton {
    id: root

    required property RemoteComponent notifications

    readonly property int unread: Number(notifications.status.unread ?? 0)
    readonly property bool quiet: notifications.status.doNotDisturb ?? ShellSettings.doNotDisturb

    visible: notifications.available
    text: unread > 0 ? qsTr("Notifications, %1 unread").arg(unread) : qsTr("Notifications")
    tooltip: quiet ? qsTr("%1\nDo not disturb is on").arg(text) : text
    onClicked: notifications.toggle("history")

    contentItem: Item {
        implicitWidth: Metrics.glyphSize

        Glyph {
            anchors.centerIn: parent
            name: root.quiet ? "bell-off" : "bell"
        }

        Rectangle {
            x: parent.width / 2 + 1
            y: parent.height / 2 - Metrics.glyphSize / 2 - 3
            width: Math.max(height, count.implicitWidth + 7)
            height: 14
            radius: 7
            color: Theme.colors.accent
            scale: root.unread > 0 ? 1 : 0

            Behavior on scale {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutBack
                }
            }

            NexusLabel {
                id: count

                anchors.centerIn: parent
                text: root.unread > 99 ? qsTr("99+") : String(Math.max(1, root.unread))
                color: Theme.colors.onAccent
                font.pixelSize: 10
                font.weight: Font.Bold
                wrapMode: Text.NoWrap
                Accessible.ignored: true
            }
        }
    }
}
