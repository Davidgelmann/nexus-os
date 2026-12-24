import QtQuick
import Nexus.UI

// A battery that is as full as the real one.
Item {
    id: root

    property real percentage: 0
    property bool charging: false
    readonly property bool low: percentage <= 15 && !charging

    implicitWidth: 25
    implicitHeight: 13
    Accessible.ignored: true

    Rectangle {
        id: body

        width: 22
        height: parent.height
        radius: 4
        color: "transparent"
        border.width: 1.5
        border.color: Qt.alpha(Theme.colors.textPrimary, 0.55)

        Rectangle {
            x: 3
            y: 3
            width: Math.max(1.5, (parent.width - 6) * Math.max(0, Math.min(100, root.percentage)) / 100)
            height: parent.height - 6
            radius: 1.5
            color: root.charging ? Theme.colors.accent : Theme.colors.textPrimary

            Behavior on width {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }

            // An empty battery asks for attention without a colour of its own.
            SequentialAnimation on opacity {
                running: root.low && Theme.durationNormal > 0
                loops: 3
                alwaysRunToEnd: true

                NumberAnimation {
                    to: 0.2
                    duration: 400
                }
                NumberAnimation {
                    to: 1
                    duration: 400
                }
            }
        }
    }

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: 23
        width: 2
        height: 5
        radius: 1
        color: Qt.alpha(Theme.colors.textPrimary, 0.55)
    }

    Glyph {
        anchors.centerIn: body
        visible: root.charging
        name: "bolt"
        size: 13
    }
}
