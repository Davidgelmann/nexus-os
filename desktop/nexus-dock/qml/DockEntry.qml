import QtQuick
import Nexus.UI

// One application in the dock. The dock decides where it is.
Item {
    id: root

    required property string key
    required property string name
    required property var icon
    required property int slot
    required property int windowCount
    required property bool active
    required property bool minimized
    required property bool starting
    required property bool attention
    required property bool leaving

    property real restingX: 0
    property real size: 48
    property int resolution: 48
    // 0 at rest, 1 below the pointer.
    property real swell: 0
    property real growth: 0.2
    property bool pressed: false
    property bool highlighted: false
    // Nobody sees the dock, so nothing needs to move.
    property bool hidden: false
    // The entry follows the pointer, so its own position waits.
    property bool following: false

    property real animatedX: restingX
    // 0 while the entry is not there yet or no longer.
    property real presence: 0

    signal activated
    signal menuRequested
    // The icon reached its place.
    signal settled

    width: size
    height: size
    opacity: Math.min(1, presence)

    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.description: starting ? qsTr("Starting") : attention ? qsTr("Needs attention") : windowCount > 0 ? qsTr("%n window(s)", "", windowCount) : qsTr("Not running")
    Accessible.focusable: false
    Accessible.ignored: leaving
    Accessible.onPressAction: root.activated()
    Accessible.onToggleAction: root.menuRequested()

    Component.onCompleted: presence = Qt.binding(() => root.leaving ? 0 : 1)

    Behavior on presence {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: root.leaving ? Easing.InCubic : Easing.OutBack
        }
    }
    Behavior on animatedX {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
            onRunningChanged: {
                if (!running) {
                    root.settled();
                }
            }
        }
    }

    // Marks the target of a drop or an open menu.
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Theme.spaceXs
        radius: Math.min(Theme.radiusMd + Theme.spaceXs, width * 0.3)
        color: Theme.colors.accent
        opacity: root.highlighted ? 0.22 : 0
        scale: picture.scale
        transformOrigin: Item.Bottom

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }

    Item {
        id: picture

        property real press: root.pressed ? 0.88 : 1
        property real hop: 0

        width: parent.width
        height: parent.height
        y: -root.swell * root.size * 0.06 - hop * root.size * 0.28
        transformOrigin: Item.Bottom
        scale: (1 + root.growth * root.swell) * press * Math.max(0.01, root.presence)

        Behavior on press {
            NumberAnimation {
                duration: Theme.durationFast
                easing.type: root.pressed ? Easing.OutCubic : Easing.OutBack
            }
        }

        TaskIcon {
            id: taskIcon

            anchors.fill: parent
            icon: root.icon
            resolution: root.resolution

            // Breathes while the application starts.
            SequentialAnimation on opacity {
                running: root.starting && !Theme.reducedMotion
                loops: Animation.Infinite
                alwaysRunToEnd: true

                NumberAnimation {
                    to: 0.45
                    duration: 3 * Theme.durationNormal
                    easing.type: Easing.InOutSine
                }
                NumberAnimation {
                    to: 1
                    duration: 3 * Theme.durationNormal
                    easing.type: Easing.InOutSine
                }
            }
        }

        // Two soft hops and a pause while a window asks for attention.
        SequentialAnimation on hop {
            running: root.attention && !root.hidden && !Theme.reducedMotion
            loops: Animation.Infinite
            alwaysRunToEnd: true

            NumberAnimation {
                to: 1
                duration: Theme.durationNormal
                easing.type: Easing.OutQuad
            }
            NumberAnimation {
                to: 0
                duration: Theme.durationNormal
                easing.type: Easing.InQuad
            }
            NumberAnimation {
                to: 0.4
                duration: Theme.durationFast
                easing.type: Easing.OutQuad
            }
            NumberAnimation {
                to: 0
                duration: Theme.durationFast
                easing.type: Easing.InQuad
            }
            PauseAnimation {
                duration: 1800
            }
        }

        // Stays visible between the hops and with Reduce motion.
        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: -2
            width: Math.max(10, Math.round(root.size * 0.24))
            height: width
            radius: width / 2
            color: Theme.colors.accent
            border.width: 2
            border.color: Theme.colors.surface
            scale: root.attention ? 1 : 0

            Behavior on scale {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutBack
                }
            }
        }
    }

    RunningIndicator {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.bottom
        anchors.topMargin: 4
        windowCount: root.windowCount
        active: root.active
        minimized: root.minimized
        starting: root.starting
        travel: root.size * 0.5
    }
}
