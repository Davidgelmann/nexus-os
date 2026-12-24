import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Switch over the full width with an optional explanation below its text. The
// owner changes `value` on `edited`. If it does not, the switch goes back.
ColumnLayout {
    id: root

    property bool value: false
    property string text
    property string description
    property alias switchName: control.objectName

    signal edited(bool on)

    Layout.fillWidth: true
    spacing: 0

    NexusSwitch {
        id: control

        Layout.fillWidth: true
        text: root.text
        checked: root.value
        onToggled: {
            root.edited(checked);
            settle.restart();
        }

        Accessible.name: root.text
        Accessible.description: root.description
    }

    // Long enough for a file or a service to report the new value.
    Timer {
        id: settle

        interval: 1500
        onTriggered: control.checked = Qt.binding(() => root.value)
    }

    NexusLabel {
        Layout.fillWidth: true
        Layout.rightMargin: 44 + Theme.spaceMd
        // The switch is taller than its text.
        Layout.topMargin: -Theme.spaceSm
        visible: text.length > 0
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        text: root.description
    }
}
