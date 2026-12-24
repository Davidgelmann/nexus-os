pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Droplets below an icon. One for each window, up to three. The first one
// flows into a bar while the application is active, and runs to and fro while
// it starts. Droplets are hollow when all windows are minimised.
Item {
    id: root

    property int windowCount: 0
    property bool active: false
    property bool minimized: false
    property bool starting: false
    // How far the droplet runs while the application starts.
    property real travel: 24

    readonly property int thickness: 4
    readonly property int visibleDrops: starting ? 1 : Math.min(3, windowCount)

    implicitWidth: drops.width
    implicitHeight: thickness
    Accessible.ignored: true

    Row {
        id: drops

        // -1 to 1.
        property real swing: 0

        x: swing * root.travel / 2 - (root.windowCount > 0 || root.starting ? 0 : width / 2)

        SequentialAnimation on swing {
            running: root.starting && !Theme.reducedMotion
            loops: Animation.Infinite

            NumberAnimation {
                to: 1
                duration: 2 * Theme.durationNormal
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                to: -1
                duration: 4 * Theme.durationNormal
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                to: 0
                duration: 2 * Theme.durationNormal
                easing.type: Easing.InOutSine
            }
        }
        NumberAnimation on swing {
            running: !root.starting
            to: 0
            duration: Theme.durationFast
        }

        Repeater {
            model: 3

            Item {
                id: drop

                required property int index
                readonly property bool present: index < root.visibleDrops
                readonly property int length: index === 0 && (root.active || root.starting) ? 4 * root.thickness : root.thickness
                property real extent: present ? length : 0

                // The gap to the next droplet belongs to this one.
                width: extent + (index + 1 < root.visibleDrops ? 3 : 0)
                height: root.thickness

                Behavior on extent {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }

                Rectangle {
                    readonly property bool hollow: root.minimized && !root.starting

                    width: drop.extent
                    height: root.thickness
                    radius: root.thickness / 2
                    color: hollow ? "transparent" : root.active || root.starting ? Theme.colors.accent : Theme.colors.textSecondary
                    border.width: hollow ? 1 : 0
                    border.color: Theme.colors.textSecondary
                    opacity: Math.min(1, drop.extent / root.thickness)

                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.durationFast
                        }
                    }
                }
            }
        }
    }
}
