import QtQuick
import QtQuick.Layouts
import Nexus.UI

// A fact: its name on the left and its value on the right, or below in a
// narrow place. Hidden while there is no value.
GridLayout {
    id: root

    property string name
    property string value

    readonly property bool narrow: width < 380

    Layout.fillWidth: true
    visible: value.length > 0
    columns: narrow ? 1 : 2
    columnSpacing: Theme.spaceMd
    rowSpacing: 2

    Accessible.role: Accessible.StaticText
    Accessible.name: name + ": " + value

    NexusLabel {
        Layout.preferredWidth: root.narrow ? -1 : 160
        Layout.fillWidth: root.narrow
        Layout.alignment: Qt.AlignTop
        role: NexusLabel.Role.Secondary
        text: root.name
        Accessible.ignored: true
    }

    NexusLabel {
        objectName: "infoValue"
        Layout.fillWidth: true
        text: root.value
        Accessible.ignored: true
    }
}
