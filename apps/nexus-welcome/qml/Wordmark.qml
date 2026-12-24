pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// The name of the system in wide, light letters that rise one after another
// when the window opens. There is no logo yet.
Item {
    id: root

    property int letterGap: 14
    property real progress: 1

    readonly property list<string> letters: ["N", "E", "X", "U", "S"]

    function play(): void {
        if (!Theme.reducedMotion)
            entrance.start();
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    Accessible.role: Accessible.Heading
    Accessible.name: "NEXUS"

    Row {
        id: row

        spacing: root.letterGap

        Repeater {
            model: root.letters

            NexusLabel {
                id: letter

                required property string modelData
                required property int index
                // Letters overlap in time: each one takes half of the total.
                readonly property real own: Math.max(0, Math.min(1, root.progress * 2 - index / 4))

                role: NexusLabel.Role.Display
                text: modelData
                opacity: own
                Accessible.ignored: true
                transform: Translate {
                    y: 28 * (1 - letter.own) * (1 - letter.own)
                }
            }
        }
    }

    NumberAnimation {
        id: entrance

        target: root
        property: "progress"
        from: 0
        to: 1
        duration: 2 * Theme.durationSlow
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Theme.easeGlide
    }
}
