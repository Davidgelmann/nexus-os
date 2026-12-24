import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Card with one live graph, its scale and its current value.
NexusCard {
    id: root

    property string symbol
    property string label
    property string value
    property string detail
    property list<real> values
    property real maximum: 1
    property int unit: Format.Unit.Share
    property int plotHeight: 112
    // Off: `extra` is shown instead of the graph.
    property bool showPlot: true
    default property alias extra: holder.data
    property alias headerItems: header.trailing

    Layout.fillWidth: true
    Layout.fillHeight: true

    CardHeader {
        id: header

        symbol: root.symbol
        text: root.label
        value: root.value
    }

    NexusLabel {
        Layout.fillWidth: true
        Layout.topMargin: -Theme.spaceSm
        visible: text.length > 0
        role: NexusLabel.Role.Secondary
        text: root.detail
    }

    ColumnLayout {
        id: holder

        Layout.fillWidth: true
        visible: children.length > 0 && !root.showPlot
        spacing: Theme.spaceMd
    }

    ColumnLayout {
        id: frame

        visible: root.showPlot
        Layout.fillWidth: true
        spacing: Theme.spaceXs

        NexusLabel {
            Layout.alignment: Qt.AlignRight
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: Format.value(root.maximum, root.unit)
            Accessible.ignored: true
        }

        HistoryPlot {
            Layout.fillWidth: true
            Layout.preferredHeight: root.plotHeight
            accessibleName: root.label
            values: root.values
            maximum: root.maximum
            unit: root.unit
        }

        RowLayout {
            Layout.fillWidth: true

            NexusLabel {
                Layout.fillWidth: true
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                text: qsTr("1 minute ago")
                Accessible.ignored: true
            }

            NexusLabel {
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                text: qsTr("Now")
                Accessible.ignored: true
            }
        }
    }
}
