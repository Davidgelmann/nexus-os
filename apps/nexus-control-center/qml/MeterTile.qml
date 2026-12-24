import QtQuick
import QtQuick.Layouts
import Nexus.UI

// One number of the overview, with a bar if it is a share of something.
NexusCard {
    id: root

    property string symbol
    property string label
    property string value
    property string detail
    // -1: no bar.
    property real share: -1
    property bool critical: false

    Layout.fillWidth: true
    Layout.fillHeight: true

    CardHeader {
        symbol: root.symbol
        text: root.label
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Title
            elide: Text.ElideRight
            wrapMode: Text.NoWrap
            text: root.value
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            elide: Text.ElideRight
            wrapMode: Text.NoWrap
            text: root.detail
        }
    }

    Item {
        Layout.fillHeight: true
    }

    UsageBar {
        Layout.fillWidth: true
        visible: root.share >= 0
        accessibleName: root.label
        share: root.share
        critical: root.critical
    }
}
