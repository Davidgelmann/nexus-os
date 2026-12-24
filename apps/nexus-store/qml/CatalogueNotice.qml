import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

// Shown instead of a list while there is no catalogue. Says why, and offers
// only what can work now.
ColumnLayout {
    id: root

    readonly property bool anyReady: Store.flatpakReady || Store.ubuntuReady
    readonly property bool missingFlathub: Store.flatpakReady && Store.flatpak !== null && Store.flatpak.flathub === "missing"
    readonly property bool working: Store.loading || Store.refreshing || (Store.checkingSources && !anyReady)

    spacing: Theme.spaceMd

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.working
        spacing: Theme.spaceMd

        NexusLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            role: NexusLabel.Role.Secondary
            text: Store.refreshing ? qsTr("Getting the catalogue. This can take a few minutes.") : qsTr("Reading the catalogue")
        }

        NexusProgressBar {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 240
            indeterminate: true
            accessibleName: qsTr("Reading the catalogue")
        }
    }

    EmptyState {
        Layout.fillWidth: true
        visible: !root.working
        symbol: root.anyReady ? "download-symbolic" : "dialog-warning-symbolic"
        title: root.anyReady ? qsTr("The catalogue is not here yet") : qsTr("The software services are not available")
        text: {
            if (!root.anyReady)
                return qsTr("Neither Flatpak nor Ubuntu's package service answers, so applications can not be listed or installed. Restart the computer if this does not change.");
            if (Store.catalogueError.length > 0)
                return qsTr("The catalogue could not be read. Getting it again may help. Message: %1").arg(Store.catalogueError);
            return qsTr("The list of applications has to be downloaded once before you can look for something.");
        }

        NexusButton {
            objectName: "getCatalogue"
            visible: root.anyReady
            kind: NexusButton.Kind.Primary
            symbol: "download-symbolic"
            text: qsTr("Get the catalogue")
            onClicked: Store.refresh()
        }

        NexusButton {
            objectName: "addFlathubHere"
            visible: root.missingFlathub
            text: qsTr("Add Flathub")
            onClicked: Store.enableFlathub()
        }
    }
}
