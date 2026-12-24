import QtQuick
import QtQuick.Layouts
import Nexus.UI

// A name and its value. Hidden while the value is empty.
RowLayout {
    id: root

    property string label
    property string value

    visible: value.length > 0
    Layout.fillWidth: true
    spacing: Theme.spaceMd

    Accessible.role: Accessible.Grouping
    Accessible.name: label + ": " + value

    NexusLabel {
        Layout.preferredWidth: 128
        Layout.alignment: Qt.AlignTop
        role: NexusLabel.Role.Secondary
        text: root.label
    }

    NexusLabel {
        Layout.fillWidth: true
        text: root.value
    }
}
