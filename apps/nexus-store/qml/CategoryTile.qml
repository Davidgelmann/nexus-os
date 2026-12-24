import QtQuick
import QtQuick.Layouts
import Nexus.UI

Tile {
    id: root

    required property var modelData

    // AppStream names coloured icons. These are the matching symbols.
    function symbolFor(icon: string): string {
        const symbols = {
            "applications-engineering": "applications-development",
            "accessories-dictionary": "applications-education"
        };
        const name = symbols[icon] ?? icon;
        return name.endsWith("-symbolic") ? name : name + "-symbolic";
    }

    objectName: "category-" + modelData.id
    implicitHeight: 72
    text: modelData.name + ", " + detail.text

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 12

        IconBadge {
            size: 40
            symbol: root.symbolFor(root.modelData.icon)
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            NexusLabel {
                Layout.fillWidth: true
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                text: root.modelData.name
            }

            NexusLabel {
                id: detail

                Layout.fillWidth: true
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
                text: root.modelData.count === 1 ? qsTr("1 application") : qsTr("%1 applications").arg(root.modelData.count.toLocaleString(Qt.locale(), "f", 0))
            }
        }
    }
}
