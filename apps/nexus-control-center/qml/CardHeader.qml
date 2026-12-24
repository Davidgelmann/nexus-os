import QtQuick
import QtQuick.Layouts
import Nexus.UI

// First row of a card: symbol, title and what belongs to all of the card.
RowLayout {
    id: root

    property string symbol
    property string text
    property string value
    default property alias trailing: holder.data

    Layout.fillWidth: true
    spacing: Theme.spaceSm + Theme.spaceXs

    NexusSymbol {
        visible: root.symbol.length > 0
        name: root.symbol
        size: 22
        color: Theme.colors.accent
    }

    NexusLabel {
        Layout.fillWidth: true
        role: NexusLabel.Role.Heading
        elide: Text.ElideRight
        wrapMode: Text.NoWrap
        text: root.text
    }

    NexusLabel {
        visible: root.value.length > 0
        role: NexusLabel.Role.Heading
        text: root.value
    }

    RowLayout {
        id: holder

        visible: children.length > 0
        spacing: Theme.spaceSm
    }
}
