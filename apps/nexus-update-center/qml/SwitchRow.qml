import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Setting with an explanation and a switch that stays at the end of the row,
// also in a narrow window.
RowLayout {
    id: root

    required property string text
    required property string description
    property bool checked: false
    property alias switchName: control.objectName

    signal toggled(bool checked)

    spacing: Theme.spaceMd

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        NexusLabel {
            Layout.fillWidth: true
            text: root.text
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: root.description
        }
    }

    NexusSwitch {
        id: control

        implicitWidth: 44
        checked: root.checked
        Accessible.name: root.text
        onToggled: root.toggled(checked)
    }
}
