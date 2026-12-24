import QtQuick
import Nexus.UI

// Symbol on a soft accent-coloured tile.
Rectangle {
    id: root

    property alias symbol: glyph.name
    property int size: 44

    implicitWidth: size
    implicitHeight: size
    radius: Theme.radiusMd
    color: Theme.colors.accentSubtle

    NexusSymbol {
        id: glyph

        anchors.centerIn: parent
        size: Math.round(root.size / 2)
        color: Theme.colors.accent
    }
}
