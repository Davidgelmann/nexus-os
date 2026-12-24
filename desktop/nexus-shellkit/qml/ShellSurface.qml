import QtQuick
import Nexus.UI

// The glass body of a panel, dock, card or popup on the desktop. KWin blurs
// what is behind it. Children are placed on top, inside the shape.
Item {
    id: root

    property real radius: Theme.radiusLg
    // Size of the shadow outside the shape. 0 has none.
    property int elevation: 1
    // A highlight follows the pointer.
    property bool interactive: false
    // Limits clicks in this window to the surfaces that set it.
    property bool input: false
    default property alias content: body.data

    GlassSurface {
        anchors.fill: parent
        radius: root.radius
        elevation: root.elevation
        interactive: root.interactive
    }

    SurfaceRegion {
        anchors.fill: parent
        radius: root.radius
        blur: !Theme.reducedTransparency
        input: root.input
    }

    Item {
        id: body

        anchors.fill: parent
    }
}
