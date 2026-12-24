pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Asks before an application is removed, and says what goes with it.
NexusDialog {
    id: root

    required property ApplicationDetails details

    readonly property bool flatpak: details.source === "flatpak"
    readonly property bool blocked: details.essential.length > 0 || details.planError.length > 0
    readonly property var listed: details.essential.length > 0 ? details.essential : details.alsoRemoved

    title: qsTr("Remove %1?").arg(details.name)
    text: {
        if (details.planning)
            return qsTr("Checking what else would be removed.");
        if (details.essential.length > 0)
            return qsTr("This can not be removed, because these parts of the system would go with it:");
        if (details.planError.length > 0)
            return details.planError;
        if (details.alsoRemoved.length > 0)
            return qsTr("These packages need it and would be removed as well:");
        return flatpak ? qsTr("You can install it again at any time.") : qsTr("Nothing else will be removed. Its settings in your home folder stay.");
    }
    destructive: true
    confirmText: details.alsoRemoved.length > 0 ? qsTr("Remove all") : qsTr("Remove")
    confirmEnabled: !details.planning && !blocked
    cancelText: blocked ? qsTr("Close") : qsTr("Cancel")
    onOpened: deleteData.checked = false
    onAccepted: Store.remove(details.key, details.source, details.alsoRemoved, flatpak && deleteData.checked)

    NexusProgressBar {
        Layout.fillWidth: true
        visible: root.details.planning
        indeterminate: true
        accessibleName: qsTr("Checking what else would be removed")
    }

    Flickable {
        objectName: "removalList"
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(packages.implicitHeight, 200)
        visible: !root.details.planning && root.listed.length > 0
        contentHeight: packages.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        NexusLabel {
            id: packages

            width: parent.width
            font.weight: Font.DemiBold
            text: root.listed.join("\n")
        }
    }

    NexusSwitch {
        id: deleteData

        objectName: "deleteData"
        Layout.fillWidth: true
        visible: root.flatpak
        text: qsTr("Also delete its settings and data")
    }
}
