import QtQuick
import QtQuick.Layouts

// Raised surface that stacks its children vertically.
Rectangle {
    id: root

    default property alias content: column.data

    implicitWidth: column.implicitWidth + 2 * Theme.spaceLg
    implicitHeight: column.implicitHeight + 2 * Theme.spaceLg
    color: Theme.colors.surface
    radius: Theme.radiusLg
    border.width: 1
    border.color: Theme.colors.border

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: Theme.spaceLg
        spacing: Theme.spaceMd
    }
}
