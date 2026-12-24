import QtQuick
import Nexus.UI

// Says that the computer runs from a snapshot, where changes do not last.
PanelButton {
    id: root

    visible: SystemState.inSnapshot
    text: qsTr("Snapshot")
    tooltip: qsTr("You started a snapshot of the system.\nChanges to the system are lost at the next restart.")
    Accessible.description: tooltip

    contentItem: Row {
        spacing: Theme.spaceSm

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: Theme.colors.accent
        }

        NexusLabel {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font.pixelSize: Theme.fontBody - 1
            font.weight: Font.DemiBold
            wrapMode: Text.NoWrap
            Accessible.ignored: true
        }
    }
}
