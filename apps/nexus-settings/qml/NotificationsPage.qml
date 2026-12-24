import QtQuick
import Nexus.UI
import Nexus.ShellKit
import Nexus.Settings

NexusPage {
    objectName: "notificationsPage"
    title: qsTr("Notifications")

    ConnectCard {
        ToggleRow {
            switchName: "doNotDisturb"
            text: qsTr("Do not disturb")
            description: qsTr("New notifications wait in the list instead of popping up. Quick settings has the same switch.")
            value: ShellSettings.doNotDisturb
            onEdited: on => ShellSettings.doNotDisturb = on
        }
    }
}
