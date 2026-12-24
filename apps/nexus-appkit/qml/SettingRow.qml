import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Label with an optional explanation on the left and a control on the right. In
// a narrow place the control moves below.
GridLayout {
    id: root

    property string text
    property string description
    default property alias control: holder.data

    readonly property bool narrow: width < 440

    columns: narrow ? 1 : 2
    columnSpacing: Theme.spaceMd
    rowSpacing: Theme.spaceSm

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        NexusLabel {
            Layout.fillWidth: true
            text: root.text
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
        id: holder

        Layout.fillWidth: root.narrow
        Layout.alignment: root.narrow ? Qt.AlignLeft : Qt.AlignRight
        spacing: Theme.spaceSm
    }
}
