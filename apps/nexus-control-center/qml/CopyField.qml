import QtQuick
import QtQuick.Layouts
import Nexus.UI

// A line of text to copy, with what it is for.
ColumnLayout {
    id: root

    property string label
    property string value
    property bool copied: false

    function copy(): void {
        field.selectAll();
        field.copy();
        field.deselect();
        copied = true;
        reset.restart();
    }

    spacing: Theme.spaceXs

    Timer {
        id: reset

        interval: 3000
        onTriggered: root.copied = false
    }

    NexusLabel {
        Layout.fillWidth: true
        text: root.label
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        NexusTextField {
            id: field

            Layout.fillWidth: true
            readOnly: true
            font.family: "monospace"
            text: root.value
            Accessible.name: root.label
            // A narrow window shows the start, not the end.
            Component.onCompleted: cursorPosition = 0
        }

        NexusIconButton {
            objectName: "copyButton"
            symbol: root.copied ? "checkmark-symbolic" : "edit-copy-symbolic"
            text: root.copied ? qsTr("Copied") : qsTr("Copy: %1").arg(root.label)
            onClicked: root.copy()
        }
    }
}
