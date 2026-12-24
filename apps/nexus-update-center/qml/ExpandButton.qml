import QtQuick
import Nexus.UI

// Heading of a list that opens and closes, with an arrow that turns.
NexusListItem {
    id: root

    property bool expanded: false

    Accessible.role: Accessible.Button
    Accessible.description: expanded ? qsTr("Opened") : qsTr("Closed")

    NexusSymbol {
        name: "go-down-symbolic"
        size: 16
        color: Theme.colors.textSecondary
        rotation: root.expanded ? 180 : 0

        Behavior on rotation {
            NumberAnimation {
                duration: Theme.durationSlow
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }
    }
}
