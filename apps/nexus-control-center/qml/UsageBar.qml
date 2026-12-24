import QtQuick
import Nexus.UI

// How much of something is used. Red when it is nearly full.
Item {
    id: root

    property real share: 0
    property bool critical: false
    property string accessibleName

    readonly property color fill: critical ? Theme.colors.danger : Theme.colors.accent

    implicitWidth: 120
    implicitHeight: 8

    Accessible.role: Accessible.ProgressBar
    Accessible.name: accessibleName + ", " + Format.percent(share)

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: Qt.alpha(root.fill, 0.18)
    }

    Rectangle {
        // A little stays visible and round, unless nothing is used.
        width: root.share > 0 ? Math.max(height, parent.width * Math.min(1, root.share)) : 0
        height: parent.height
        radius: height / 2
        color: root.fill

        // A hidden page would otherwise keep the window drawing.
        Behavior on width {
            enabled: root.visible

            NumberAnimation {
                duration: Theme.durationSlow
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }

        Behavior on color {
            enabled: root.visible

            ColorAnimation {
                duration: Theme.durationNormal
            }
        }
    }
}
