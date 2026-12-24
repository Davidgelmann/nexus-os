import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.System
import Nexus.Settings

// Switch over the full width with an optional explanation below its text.
ColumnLayout {
    id: root

    required property NexusService service
    property bool serviceValue: false
    property string text
    property string description
    property alias switchName: control.objectName

    signal edited(bool on)

    Layout.fillWidth: true
    spacing: 0

    ServiceSwitch {
        id: control

        Layout.fillWidth: true
        service: root.service
        serviceValue: root.serviceValue
        text: root.text
        onEdited: on => root.edited(on)
    }

    NexusLabel {
        Layout.fillWidth: true
        // The switch is taller than its text.
        Layout.topMargin: -Theme.spaceSm
        Layout.rightMargin: 44 + Theme.spaceMd
        visible: text.length > 0
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        text: root.description
    }
}
