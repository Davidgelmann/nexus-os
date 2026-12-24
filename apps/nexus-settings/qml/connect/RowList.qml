import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Column of rows from a KeyedListModel. New rows fade in and moved ones travel.
Column {
    Layout.fillWidth: true
    spacing: Theme.spaceXs

    add: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.durationNormal
        }
    }

    move: Transition {
        NumberAnimation {
            property: "y"
            duration: Theme.durationSlow
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }

        // A move can interrupt the fade of a new row.
        NumberAnimation {
            property: "opacity"
            to: 1
            duration: Theme.durationNormal
        }
    }
}
