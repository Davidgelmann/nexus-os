pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Round symbol of the current state. Dots travel around it while work runs.
Item {
    id: root

    property string symbol
    property bool busy: false
    property bool danger: false

    readonly property color tone: danger ? Theme.colors.danger : Theme.colors.accent

    implicitWidth: 64
    implicitHeight: 64
    Accessible.ignored: true

    onSymbolChanged: {
        if (!Theme.reducedMotion)
            pop.restart();
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: root.danger ? Qt.alpha(Theme.colors.danger, 0.14) : Theme.colors.accentSubtle

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationSlow
            }
        }
    }

    Item {
        anchors.fill: parent
        opacity: root.busy ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationSlow
            }
        }

        RotationAnimator on rotation {
            running: root.busy && root.visible && !Theme.reducedMotion
            from: 0
            to: 360
            duration: 1600
            loops: Animation.Infinite
        }

        Repeater {
            model: 9

            Item {
                id: dot

                required property int index

                anchors.fill: parent
                rotation: -11 * index

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 3
                    width: 5 - dot.index * 0.35
                    height: width
                    radius: width / 2
                    color: root.tone
                    opacity: 1 - dot.index / 9
                }
            }
        }
    }

    NexusSymbol {
        id: picture

        anchors.centerIn: parent
        name: root.symbol
        size: 28
        color: root.tone
    }

    NumberAnimation {
        id: pop

        target: picture
        property: "scale"
        from: 0.6
        to: 1
        duration: Theme.durationSlow
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Theme.easeSpring
    }
}
