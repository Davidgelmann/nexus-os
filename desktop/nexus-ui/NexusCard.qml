import QtQuick
import QtQuick.Layouts

// Pane of glass that stacks its children vertically.
Item {
    id: root

    default property alias content: column.data
    property alias radius: glass.radius
    property alias elevation: glass.elevation

    implicitWidth: column.implicitWidth + 2 * Theme.spaceLg
    implicitHeight: column.implicitHeight + 2 * Theme.spaceLg

    GlassSurface {
        id: glass

        anchors.fill: parent
        radius: Theme.radiusXl
    }

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: Theme.spaceLg
        spacing: Theme.spaceMd
    }
}
