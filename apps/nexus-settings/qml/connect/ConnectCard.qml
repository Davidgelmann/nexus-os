import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Card with a heading. `actions` are controls at the end of the heading.
NexusCard {
    id: root

    property string title
    property string description
    property alias actions: actionRow.data

    Layout.fillWidth: true

    RowLayout {
        Layout.fillWidth: true
        visible: root.title.length > 0
        spacing: Theme.spaceSm

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            NexusLabel {
                Layout.fillWidth: true
                role: NexusLabel.Role.Heading
                text: root.title
            }

            NexusLabel {
                Layout.fillWidth: true
                visible: text.length > 0
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                text: root.description
            }
        }

        RowLayout {
            id: actionRow

            Layout.alignment: Qt.AlignTop
            spacing: Theme.spaceSm
        }
    }
}
