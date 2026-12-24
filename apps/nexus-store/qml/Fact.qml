import QtQuick
import QtQuick.Layouts
import Nexus.UI

// A value with its name above it.
ColumnLayout {
    id: root

    property alias label: labelText.text
    property alias value: valueText.text

    Layout.fillWidth: true
    Layout.alignment: Qt.AlignTop
    spacing: 2

    NexusLabel {
        id: labelText

        Layout.fillWidth: true
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
    }

    NexusLabel {
        id: valueText

        Layout.fillWidth: true
        maximumLineCount: 3
        elide: Text.ElideRight
    }
}
