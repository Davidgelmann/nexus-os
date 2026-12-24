pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// A row of dots. A drop marks the current one and flows to the next.
Item {
    id: root

    required property list<string> names
    property int currentIndex: 0

    readonly property int dot: Theme.spaceSm
    readonly property int pitch: 22
    readonly property int bulge: 6

    function flow(animated: bool): void {
        const near = row.x + currentIndex * pitch - bulge;
        span.moveTo(near, near + dot + 2 * bulge, animated);
    }

    implicitWidth: (names.length - 1) * pitch + dot + 2 * Theme.spaceMd
    implicitHeight: Theme.spaceLg

    Accessible.role: Accessible.StaticText
    Accessible.name: qsTr("Step %1 of %2: %3").arg(currentIndex + 1).arg(names.length).arg(names[currentIndex])

    onCurrentIndexChanged: flow(true)
    Component.onCompleted: flow(false)

    GlassSurface {
        anchors.fill: parent
        radius: height / 2
    }

    Item {
        id: row

        x: Theme.spaceMd
        height: parent.height

        Repeater {
            model: root.names.length

            Rectangle {
                required property int index

                x: index * root.pitch
                anchors.verticalCenter: parent.verticalCenter
                width: root.dot
                height: root.dot
                radius: root.dot / 2
                color: index < root.currentIndex ? Theme.colors.accent : Theme.colors.controlBorder
                opacity: 0.6

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.durationNormal
                    }
                }
            }
        }
    }

    Rectangle {
        // Water keeps its volume: the drop gets thinner while it is stretched.
        readonly property real stretch: width / (root.dot + 2 * root.bulge)

        objectName: "drop"
        anchors.verticalCenter: parent.verticalCenter
        x: span.near
        width: span.far - span.near
        height: (root.dot + 2) / Math.sqrt(Math.max(1, stretch))
        radius: height / 2
        color: Theme.colors.accent
    }

    LiquidSpan {
        id: span
    }
}
