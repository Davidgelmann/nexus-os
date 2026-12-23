import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Explains why there is nothing to show, for example "This folder is empty".
// Children go below the text, usually a button.
ColumnLayout {
    id: root

    property string symbol
    property string title
    property string text
    default property alias content: actions.data

    spacing: Theme.spaceSm

    NexusSymbol {
        Layout.alignment: Qt.AlignHCenter
        visible: root.symbol.length > 0
        name: root.symbol
        size: 48
        color: Theme.colors.textSecondary
    }

    NexusLabel {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        role: NexusLabel.Role.Heading
        text: root.title
    }

    NexusLabel {
        Layout.fillWidth: true
        Layout.maximumWidth: 420
        Layout.alignment: Qt.AlignHCenter
        visible: text.length > 0
        horizontalAlignment: Text.AlignHCenter
        role: NexusLabel.Role.Secondary
        text: root.text
    }

    RowLayout {
        id: actions

        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Theme.spaceSm
        visible: children.length > 0
        spacing: Theme.spaceSm
    }
}
