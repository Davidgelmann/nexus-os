import QtQuick
import QtQuick.Layouts
import Nexus.UI

RowLayout {
    id: root

    property string label
    property string value

    spacing: Theme.spaceMd

    NexusLabel {
        Layout.preferredWidth: 140
        Layout.alignment: Qt.AlignTop
        role: NexusLabel.Role.Secondary
        text: root.label
    }

    NexusLabel {
        Layout.fillWidth: true
        text: root.value.length > 0 ? root.value : qsTr("Not available")
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
    }
}
