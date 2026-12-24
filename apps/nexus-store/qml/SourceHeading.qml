import QtQuick
import QtQuick.Layouts
import Nexus.UI

RowLayout {
    id: root

    property alias symbol: badge.symbol
    property alias title: titleLabel.text
    property alias text: textLabel.text

    spacing: Theme.spaceMd

    IconBadge {
        id: badge

        Layout.alignment: Qt.AlignTop
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        NexusLabel {
            id: titleLabel

            Layout.fillWidth: true
            role: NexusLabel.Role.Heading
        }

        NexusLabel {
            id: textLabel

            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
        }
    }
}
