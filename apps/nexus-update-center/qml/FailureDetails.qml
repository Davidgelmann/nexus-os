import QtQuick
import QtQuick.Layouts
import Nexus.UI

// What the system said about a failure. It is technical and can be long, so it
// stays closed until someone wants to read it.
ColumnLayout {
    id: root

    property string message
    property bool expanded: false

    visible: message.length > 0
    spacing: Theme.spaceXs

    onMessageChanged: expanded = false

    ExpandButton {
        objectName: "failureDetailsButton"
        Layout.fillWidth: true
        text: qsTr("Technical details")
        expanded: root.expanded
        onClicked: root.expanded = !root.expanded
    }

    NexusLabel {
        objectName: "failureDetails"
        Layout.fillWidth: true
        Layout.leftMargin: Theme.spaceMd
        Layout.rightMargin: Theme.spaceMd
        visible: root.expanded
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        maximumLineCount: 12
        elide: Text.ElideRight
        text: root.message
    }
}
