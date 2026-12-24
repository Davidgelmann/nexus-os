import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

// Says why a page has nothing to offer: the service does not run, or it runs
// without the hardware or program it needs.
NexusCard {
    id: root

    required property ServiceClient client
    property string symbol
    property string missingText
    property string unavailableTitle
    property string unavailableText

    Layout.fillWidth: true
    visible: client.missing || (client.ready && !client.available)

    EmptyState {
        objectName: "serviceNotice"
        Layout.fillWidth: true
        Layout.topMargin: Theme.spaceMd
        Layout.bottomMargin: Theme.spaceMd
        symbol: root.symbol
        title: root.client.missing ? qsTr("The system service is not running") : root.unavailableTitle
        text: root.client.missing ? root.missingText + " " + qsTr("The settings appear here as soon as it runs. If they do not, sign out and in again.") : root.unavailableText
    }
}
