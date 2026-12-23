import QtQuick
import Nexus.UI

// The glass body of a panel, dock, card or popup on the desktop. KWin blurs
// what is behind it. Children are placed on top, inside the shape.
Item {
    id: root

    property real radius: Theme.radiusLg
    // Limits clicks in this window to the surfaces that set it.
    property bool input: false
    default property alias content: body.data

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: Theme.colors.surface
        border.width: 1
        border.color: Theme.colors.border
    }

    SurfaceRegion {
        anchors.fill: parent
        radius: root.radius
        input: root.input
    }

    Item {
        id: body

        anchors.fill: parent
    }
}
