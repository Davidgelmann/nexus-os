pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// The mark of the launcher button: a centre that is linked to three points.
// "Nexus" is a connection. It turns to the next point under the pointer.
Item {
    id: root

    property bool hovered: false
    property bool pressed: false

    readonly property real unit: width / 48

    // Icon themes leave a margin around their pictures. So does this.

    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        anchors.margins: Math.round(4 * root.unit)
        radius: width * 0.28
        color: Theme.colors.accentSubtle
        border.width: 1
        border.color: Qt.alpha(Theme.colors.accent, 0.25)
    }

    Item {
        // The three points are not symmetric around the centre.
        x: root.width / 2
        y: root.height / 2 + 3 * root.unit
        rotation: root.hovered ? 120 : 0
        scale: root.pressed ? 0.82 : 1

        Behavior on rotation {
            NumberAnimation {
                duration: 2 * Theme.durationNormal
                easing.type: Easing.OutBack
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }

        Repeater {
            model: 3

            Item {
                id: arm

                required property int index

                rotation: 120 * index
                transformOrigin: Item.TopLeft

                Rectangle {
                    x: -width / 2
                    y: -13 * root.unit
                    width: 3 * root.unit
                    height: 13 * root.unit
                    radius: width / 2
                    color: Theme.colors.accent
                    antialiasing: true
                }
                Rectangle {
                    x: -width / 2
                    y: -13 * root.unit - height / 2
                    width: (arm.index === 0 ? 9 : 7) * root.unit
                    height: width
                    radius: width / 2
                    color: Theme.colors.accent
                    antialiasing: true
                }
            }
        }

        Rectangle {
            x: -width / 2
            y: -height / 2
            width: 12 * root.unit
            height: width
            radius: width / 2
            color: Theme.colors.accentSubtle
            border.width: 3 * root.unit
            border.color: Theme.colors.accent
            antialiasing: true
        }
    }
}
