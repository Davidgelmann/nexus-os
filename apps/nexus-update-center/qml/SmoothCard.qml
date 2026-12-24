import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Glass card that glides to its new height when its content changes.
Item {
    id: root

    default property alias content: column.data
    // Off until the first layout, so the card does not grow when it appears.
    property bool animated: false

    implicitWidth: column.implicitWidth + 2 * Theme.spaceLg
    implicitHeight: column.implicitHeight + 2 * Theme.spaceLg

    Component.onCompleted: Qt.callLater(() => animated = true)

    Behavior on implicitHeight {
        enabled: root.animated

        NumberAnimation {
            duration: Theme.durationSlow
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }

    GlassSurface {
        anchors.fill: parent
        radius: Theme.radiusXl
        elevation: 2
    }

    Item {
        anchors.fill: parent
        clip: true

        ColumnLayout {
            id: column

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.spaceLg
            spacing: Theme.spaceMd
        }
    }
}
